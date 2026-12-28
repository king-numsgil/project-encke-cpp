#include "core/pch.hpp"

#include "terrain/octree_state.hpp"

#include "assets/asset_manager.hpp"
#include "core/log.hpp"
#include "platform/worker_pool.hpp"
#include "terrain/chunk_mesh.hpp"
#include "terrain/surface_nets.hpp"

#include <algorithm>

// A node's meshing job, its completion, and the log of where jobs' time went.
namespace encke::terrain
{
    namespace
    {
        void add(LayerTiming& sum, LayerTiming const& one)
        {
            sum.macro             += one.macro;
            sum.detail            += one.detail;
            sum.coarse            += one.coarse;
            sum.macro_evaluations += one.macro_evaluations;
        }
    }

    void TerrainOctree::submit(std::shared_ptr<Body> const& body, NodeKey const& key)
    {
        ++body->in_flight;
        Node const&                              node   = body->nodes.at(key);
        std::shared_ptr<std::atomic<bool>> const wanted = node.wanted;

        pool_->submit([this, body, key, wanted](u32 worker) -> WorkerPool::Completion {
            JobStats stats{};
            if (!wanted->load())
            {
                return [this, body, key, wanted, stats] { complete(body, key, wanted, nullptr, stats); };
            }

            Clock::time_point const start   = Clock::now();
            TerrainSampler&         sampler = body->sampler(worker);
            ChunkRequest const      request = sampler.chunk(key.origin, key.lod);

            vector<f32> probe;
            bool const  empty = certainly_empty(sampler, request, probe);
            stats.probe       = sampler.last_timing();
            if (empty)
            {
                stats.outcome = JobStats::Outcome::ProbedEmpty;
                stats.total   = std::chrono::duration<f64>(Clock::now() - start).count();
                return [this, body, key, wanted, stats] {
                    complete(body, key, wanted, std::make_shared<MeshData>(), stats);
                };
            }

            // The parent LOD's field too, for the morph targets.
            vector<f32>         samples(request.sample_count());
            vector<f32>         coarse_values(request.coarse_count());
            vector<f32vec3>     coarse_gradients(request.coarse_count());
            CoarseSamples const coarse{coarse_values, coarse_gradients};
            sampler.sample_chunk(request, samples, &coarse);
            stats.chunk = sampler.last_timing();

            SurfaceMesh mesh;
            surface_nets(samples, request.cells, body->terrain->voxel_size(key.lod), mesh, &coarse);
            add_skirts(mesh, kSkirtVoxels * static_cast<f32>(body->terrain->voxel_size(key.lod)));

            f64vec3 const corner = f64vec3{key.origin} * body->terrain->base_voxel_size;

            // The climate at every vertex, for its materials.
            size_t const count = mesh.positions.size();
            vector<f32>  x(count), y(count), z(count), temperature(count), moisture(count);
            for (size_t i = 0; i < count; ++i)
            {
                x[i] = mesh.positions[i].x;
                y[i] = mesh.positions[i].y;
                z[i] = mesh.positions[i].z;
            }
            sampler.sample_climate(corner, body->terrain->voxel_size(key.lod), x, y, z, temperature, moisture);
            stats.climate = sampler.last_timing();

            auto data = std::make_shared<MeshData>();
            to_vertices(mesh, corner, body->terrain->radius, temperature, moisture, *data);

            stats.outcome = data->indices.empty() ? JobStats::Outcome::SampledEmpty : JobStats::Outcome::Meshed;
            stats.total   = std::chrono::duration<f64>(Clock::now() - start).count();
            return [this, body, key, wanted, data, stats] { complete(body, key, wanted, data, stats); };
        }, node.priority);
    }

    void TerrainOctree::complete(std::shared_ptr<Body> const& body, NodeKey const& key,
                                 std::shared_ptr<std::atomic<bool>> const& wanted_by_job,
                                 std::shared_ptr<MeshData> const& data, JobStats const& stats)
    {
        --body->in_flight;

        LodStats& lod = body->stats[std::min<size_t>(key.lod, body->stats.size() - 1)];
        ++lod.jobs[static_cast<size_t>(stats.outcome)];
        add(lod.probe, stats.probe);
        add(lod.chunk, stats.chunk);
        add(lod.climate, stats.climate);
        lod.total += stats.total;

        bool const skipped = stats.outcome == JobStats::Outcome::Skipped;

        // The node the job was for may have gone with the impostor, and one of
        // the same key been made since, with a job of its own. This job's
        // result is then nobody's: taken, it would give the node a second
        // mesh, or a second job, and the first mesh would never be released.
        auto const found = body->nodes.find(key);
        if (found == body->nodes.end() || found->second.wanted != wanted_by_job)
        {
            return;
        }
        Node&      node   = found->second;
        bool const wanted = node.wanted->load();

        if (skipped)
        {
            // Wanted again since it was skipped: back in the queue.
            if (wanted)
            {
                submit(body, key);
            }
            else
            {
                body->nodes.erase(found);
            }
            return;
        }
        if (!wanted)
        {
            body->nodes.erase(found);
            return;
        }

        if (!data->indices.empty())
        {
            node.vertices = data->vertices.size();
            node.mesh     = assets_->add_mesh("terrain L" + std::to_string(key.lod) + " " + std::to_string(key.origin.x) +
                                                  " " + std::to_string(key.origin.y) + " " + std::to_string(key.origin.z),
                                              std::move(*data));
        }
        node.ready = true;
    }

    void TerrainOctree::log_settled(Body& body, size_t leaves)
    {
        array<u32, 32> per_lod{};
        u64            vertices = 0;
        u32            drawn    = 0;
        for (auto const& [key, node] : body.nodes)
        {
            if (node.mesh)
            {
                ++per_lod[std::min<size_t>(key.lod, per_lod.size() - 1)];
                vertices += node.vertices;
                ++drawn;
            }
        }
        string lods;
        for (size_t lod = 0; lod < per_lod.size(); ++lod)
        {
            if (per_lod[lod] > 0)
            {
                lods += " L" + std::to_string(lod) + ":" + std::to_string(per_lod[lod]);
            }
        }
        log::info("terrain: settled, %zu leaves, %u with surface drawn (%s ), %llu vertices, %.1f ms since the "
                  "last change",
                  leaves, drawn, lods.c_str(), static_cast<unsigned long long>(vertices),
                  std::chrono::duration<f64, std::milli>(Clock::now() - body.busy_since).count());

        // Where the jobs behind it went, per LOD: how each ended, and
        // the workers' milliseconds in each layer, with the macro
        // graphs' evaluations in thousands.
        for (size_t lod = 0; lod < body.stats.size(); ++lod)
        {
            LodStats const& s = body.stats[lod];
            if (std::ranges::all_of(s.jobs, [](u32 count) { return count == 0; }))
            {
                continue;
            }
            auto const ms = [](f64 seconds) { return seconds * 1000.0; };
            auto const k  = [](u64 count) { return static_cast<f64>(count) / 1000.0; };
            log::info("terrain: jobs L%zu: %u skipped, %u probed empty, %u sampled empty, %u meshed; %.1f ms: "
                      "probe macro %.1f (%.0fk) detail %.1f; chunk macro %.1f (%.0fk) detail %.1f coarse %.1f; "
                      "climate %.1f (%.0fk)",
                      lod, s.jobs[0], s.jobs[1], s.jobs[2], s.jobs[3], ms(s.total),
                      ms(s.probe.macro), k(s.probe.macro_evaluations), ms(s.probe.detail),
                      ms(s.chunk.macro), k(s.chunk.macro_evaluations), ms(s.chunk.detail), ms(s.chunk.coarse),
                      ms(s.climate.macro), k(s.climate.macro_evaluations));
        }
        body.stats = {};
    }
}
