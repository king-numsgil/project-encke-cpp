#include "core/pch.hpp"

#include "app.hpp"

#include "core/crash_report.hpp"
#include "core/log.hpp"
#include "mods/mod_host.hpp"
#include "physics/ship_flight.hpp"
#include "platform/cpu.hpp"
#include "platform/user_directory.hpp"

#include <cstdarg>

// What the engine adds to the report of a mod's exception. It is called with
// the engine whole, before anything is torn down.
namespace encke
{
    namespace
    {
        // Lines of text, put together as printf would.
        class Lines
        {
        public:
            void add(char const* fmt, ...) ENCKE_PRINTF_FORMAT(2, 3)
            {
                array<char, 1024> line{};
                std::va_list      args;
                va_start(args, fmt);
                std::vsnprintf(line.data(), line.size(), fmt, args);
                va_end(args);
                text += text.empty() ? "" : "\n";
                text += line.data();
            }

            string text;
        };

        char const* name(Movement movement)
        {
            switch (movement)
            {
            case Movement::Walk:
                return "on foot";
            case Movement::Jetpack:
                return "jetpack";
            case Movement::Seat:
                return "the pilot's seat";
            }
            return "?";
        }
    }

    string App::describe_state() const
    {
        Lines lines;
        lines.add("running for %.3f s", static_cast<f64>(log::elapsed_ms()) / 1000.0);
        lines.add("scene: %s, %s", name(scene_kind_).data(), name(movement_));
        lines.add("physics step: %llu", static_cast<unsigned long long>(physics_.steps()));
        if (runner_.running())
        {
            lines.add("scenario: %s", runner_.current().name.c_str());
            if (!runner_.out_of_steps())
            {
                lines.add("step, %u frames in: %s", runner_.step_frames(), scenario::to_json(runner_.step()).c_str());
            }
        }

        // As F3 copies it, so that a scenario can go straight there.
        if (scene_.registry.valid(scene_.camera))
        {
            lines.add("camera: %s", scenario::to_json(camera_step()).c_str());
        }
        if (scene_.registry.valid(scene_.ship))
        {
            if (auto const* const pose = scene_.registry.try_get<Transform const>(scene_.ship))
            {
                lines.add("ship at %.17g %.17g %.17g m, turned %.17g %.17g %.17g %.17g (w x y z)", pose->position.x,
                          pose->position.y, pose->position.z, pose->rotation.w, pose->rotation.x, pose->rotation.y,
                          pose->rotation.z);
            }
            if (auto const* const flight = scene_.registry.try_get<physics::ShipFlight const>(scene_.ship))
            {
                lines.add("velocity: %.17g %.17g %.17g m/s", flight->velocity.x, flight->velocity.y, flight->velocity.z);
                lines.add("spin: %.17g %.17g %.17g rad/s", flight->spin.x, flight->spin.y, flight->spin.z);
                lines.add("engines: %.17g %.17g %.17g m/s^2, throttle %.4g%s, assist %s", flight->acceleration.x,
                          flight->acceleration.y, flight->acceleration.z, flight->throttle,
                          flight->boost ? " boosted" : "", flight->assist ? "on" : "off");
            }
        }
        lines.add("entities: %zu", scene_.registry.view<Transform const>().size());

        VkPhysicalDeviceProperties const& gpu    = device_.properties();
        VkExtent2D const                  extent = swapchain_.extent();
        CpuInfo const                     cpu    = query_cpu();
        lines.add("gpu: %s, Vulkan %u.%u.%u, driver 0x%08x, vendor 0x%04x, device 0x%04x", gpu.deviceName,
                  VK_API_VERSION_MAJOR(gpu.apiVersion), VK_API_VERSION_MINOR(gpu.apiVersion),
                  VK_API_VERSION_PATCH(gpu.apiVersion), gpu.driverVersion, gpu.vendorID, gpu.deviceID);
        lines.add("picture: %ux%u", extent.width, extent.height);
        lines.add("cpu: %u physical cores, %u logical processors", cpu.physical_cores, cpu.logical_processors);
        return lines.text;
    }

    void App::stop_for_fault()
    {
        if (faulted_)
        {
            return;
        }
        faulted_ = true;
        array<ReportSection, 1> const sections{{{.title = "the engine", .text = describe_state()}}};
        crash_report_ = write_crash_report(runner_.running() ? runner_.output() : user_directory() / "crashes",
                                           mods::ModHost::fault(), sections);
    }

    bool App::stop_for_mistake()
    {
        if (scene_.mistake.empty())
        {
            return false;
        }
        // No exception of .NET's, but it is a mod's fault all the same.
        mods::engine_api().fault(scene_.mistake.data(), static_cast<i32>(scene_.mistake.size()));
        stop_for_fault();
        return true;
    }
}
