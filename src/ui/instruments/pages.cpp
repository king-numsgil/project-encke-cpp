#include "core/pch.hpp"

#include "ui/instruments/pages.hpp"

#include "mods/mod_host.hpp"
#include "render/scene.hpp"
#include "ui/instruments/page_painter.hpp"

namespace encke::instruments
{
    namespace
    {
        mods::wire::ShipData ship_data(FlightData const& data)
        {
            return mods::wire::ShipData{
                .altitude       = data.altitude,
                .speed          = data.speed,
                .vertical_speed = data.vertical,
                .throttle       = data.throttle,
                .engine_g       = data.engines,
                .pitch_rate     = data.rates.x,
                .yaw_rate       = data.rates.y,
                .roll_rate      = data.rates.z,
                .place_x        = data.place.x,
                .place_y        = data.place.y,
                .place_z        = data.place.z,
                .velocity_x     = data.velocity.x,
                .velocity_y     = data.velocity.y,
                .velocity_z     = data.velocity.z,
                .body_radius    = data.body_radius,
                .body_air       = data.body_air,
                .body_pull      = data.body_pull,
                .clock          = data.clock,
                .body           = data.body,
                .boost          = data.boost,
                .assist         = data.assist,
            };
        }
    }

    vector<mods::wire::DisplayInfo> Pages::displays(Scene const& scene)
    {
        vector<mods::wire::DisplayInfo> infos;
        for (Scene::Display const& display : scene.displays)
        {
            infos.push_back(mods::wire::DisplayInfo{
                .name        = display.name.data(),
                .name_length = static_cast<i32>(display.name.size()),
                .width       = static_cast<f32>(display.region.width) / display_scale(display.region),
                .height      = kDisplayUnits,
                .scale       = display_scale(display.region),
            });
        }
        return infos;
    }

    Pages::Result Pages::update(Scene& scene, f64 seconds, mods::ModHost const& mods, bool loading)
    {
        last_ = draw(scene, seconds, mods, loading);
        return last_;
    }

    Pages::Result Pages::draw(Scene& scene, f64 seconds, mods::ModHost const& mods, bool loading)
    {
        optional<FlightData> const data = gather(scene);
        if (!data.has_value())
        {
            return Result::Nothing;
        }
        readings_.take(*data, seconds);

        // The displays come on with the dome, and not one before the other as
        // their models land. A ship without a dome shows its pages once
        // nothing more is coming.
        if (!data->dome.has_value() && loading)
        {
            return Result::Nothing;
        }

        frames_.assign(scene.displays.size(), mods::wire::DisplayFrame{});
        domes_lit_.assign(scene.domes, 1);
        glows_.assign(scene.glows, f32vec4{0.0f});
        moves_.assign(scene.moves, 0.0f);
        plumes_.assign(scene.plumes, f32vec3{0.0f});
        mods::wire::ShipData const live = ship_data(readings_.live);
        mods::wire::ShipData const held = ship_data(readings_.held);
        if (!mods.draw_client(mods::wire::ClientFrame{
                .live          = &live,
                .held          = &held,
                .displays      = frames_.data(),
                .display_count = static_cast<i32>(frames_.size()),
                .dome_count    = static_cast<i32>(domes_lit_.size()),
                .domes_lit     = domes_lit_.data(),
                .glows         = glows_.empty() ? nullptr : &glows_.front().x,
                .glow_count    = static_cast<i32>(glows_.size()),
                .move_count    = static_cast<i32>(moves_.size()),
                .moves         = moves_.data(),
                .plumes        = plumes_.empty() ? nullptr : &plumes_.front().x,
                .plume_count   = static_cast<i32>(plumes_.size()),
            }))
        {
            return Result::Faulted;
        }
        displays_lit_.clear();
        for (mods::wire::DisplayFrame const& frame : frames_)
        {
            displays_lit_.push_back(frame.lit ? 1 : 0);
        }
        scene.set_lit(displays_lit_, domes_lit_);
        scene.set_glows(glows_);
        scene.set_moves(moves_);
        scene.set_plumes(plumes_);
        return Result::Drawn;
    }
}
