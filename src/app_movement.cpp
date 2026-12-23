#include "core/pch.hpp"

#include "app.hpp"

#include "config/physics.hpp"
#include "core/log.hpp"
#include "physics/ship_flight.hpp"

#include <cmath>

// Where the camera is and what moves it: on foot, the jetpack, the seat.
namespace encke
{
    namespace
    {
        // To `places` decimals, so a pose copied with F3 reads as numbers a
        // person would write, and writes back out as the same digits.
        array<f64, 3> rounded(f64vec3 const& v, f64 places)
        {
            f64 const scale = std::pow(10.0, places);
            return {{std::round(v.x * scale) / scale, std::round(v.y * scale) / scale,
                     std::round(v.z * scale) / scale}};
        }
    }

    void App::fly(f64 seconds)
    {
        // Not flown at all, rather than flown by nothing: an update with no
        // input still renormalises the rotation.
        if (!looking_)
        {
            return;
        }

        FlyInput const input{
            .look  = input_.axis2(actions_.look),
            .move  = f64vec3{input_.axis3(actions_.fly_move)},
            .roll  = static_cast<f64>(input_.axis1(actions_.fly_roll)),
            .wheel = input_.axis1(actions_.fly_speed),
            .fast  = input_.active(actions_.fly_fast),
            .slow  = input_.active(actions_.fly_slow),
        };

        if (Transform* const camera = scene_.registry.try_get<Transform>(scene_.camera))
        {
            fly_.update(*camera, input, seconds);
        }
    }

    Movement App::home_movement() const
    {
        return scene_kind_ == SceneKind::Space ? Movement::Seat : Movement::Walk;
    }

    bool App::set_movement(Movement movement)
    {
        if (movement != Movement::Jetpack && movement != home_movement())
        {
            log::error("movement: this scene has no place to %s",
                       movement == Movement::Walk ? "walk" : "sit and fly from");
            return false;
        }

        movement_ = movement;
        if (movement == Movement::Jetpack)
        {
            physics_.remove_character();
            // The seat may have been zoomed.
            scene_.registry.get<Camera>(scene_.camera).vertical_fov = Camera{}.vertical_fov;
            log::info("movement: jetpack (X goes back)");
            return true;
        }

        if (movement == Movement::Seat)
        {
            seat_.begin(scene_.pilot_eye);
            seat_.place(scene_.registry.get<Transform>(scene_.camera), scene_.registry.get<Camera>(scene_.camera));
            log::info("movement: in the pilot's seat (X takes the jetpack); the mouse looks, right button zooms; "
                      "W/S pitch, A/D roll, Q/E yaw, Shift/Ctrl thrust, arrows strafe, Z flight assist");
            return true;
        }

        // Standing where the camera is, eyes at its height: the character's
        // up, gravity's, needs the bodies' world transforms, which the first
        // frame has not composed yet.
        propagate_transforms(scene_.registry);
        Transform const& camera = scene_.registry.get<Transform>(scene_.camera);
        f64vec3 const    up     = physics_.up_at(scene_.registry, camera.position);
        physics_.add_character(scene_.registry, camera.position - up * config::physics().character.eye_height);
        walk_.begin(camera, up);
        log::info("movement: walking (X takes the jetpack); WASD, Shift sprints, Space jumps");
        return true;
    }

    void App::fly_ship()
    {
        physics::ShipFlight* const flight = scene_.registry.try_get<physics::ShipFlight>(scene_.ship);
        if (flight == nullptr)
        {
            return;
        }
        physics::FlightControls const centred{.turn = f64vec3{0.0}, .thrust = 0.0, .boost = false,
                                              .strafe = f64vec2{0.0}, .assist = flight->controls.assist};
        flight->controls = centred;
        if (movement_ != Movement::Seat)
        {
            return;
        }

        // The actions are as a stick reports them, back and down positive:
        // back on the stick raises the nose, as strafing up is minus y.
        f64vec3 const attitude{input_.axis3(actions_.attitude)};
        f64vec2 const strafe{input_.axis2(actions_.strafe)};
        flight->controls = physics::FlightControls{
            .turn   = f64vec3{attitude.y, attitude.z, attitude.x},
            .thrust = static_cast<f64>(input_.axis1(actions_.thrust)),
            .boost  = input_.active(actions_.boost),
            .strafe = f64vec2{strafe.x, -strafe.y},
            .assist = centred.assist,
        };
    }

    void App::read_walk_input()
    {
        walk_input_ = WalkInput{
            .look   = input_.axis2(actions_.look),
            .move   = f64vec2{input_.axis2(actions_.walk_move)},
            .sprint = input_.active(actions_.sprint),
            .jump   = input_.active(actions_.jump),
        };
    }

    void App::place_camera(f64vec3 const& eye, f64vec3 const& target, f64vec3 const& up)
    {
        Frame const frame  = camera_frame();
        Transform&  camera = scene_.registry.get<Transform>(scene_.camera);
        camera.position    = frame.origin + frame.rotation * eye;
        fly_.aim(camera, frame.rotation * (target - eye), frame.rotation * up);

        // Walking, the character is moved under the new eye, still, and
        // looks where the camera was aimed.
        if (movement_ == Movement::Walk)
        {
            f64vec3 const ground_up = physics_.up_at(scene_.registry, camera.position);
            physics_.teleport_character(camera.position - ground_up * config::physics().character.eye_height);
            walk_.begin(camera, ground_up);
        }
    }

    App::Frame App::camera_frame() const
    {
        bool const riding = scene_.registry.get<Transform>(scene_.camera).parent != entt::null;
        return riding ? Frame{} : Frame{.origin = scene_.origin(), .rotation = scene_.rotation()};
    }

    scenario::Camera App::camera_step() const
    {
        // The target is 10 m ahead.
        Frame const      frame  = camera_frame();
        Transform const& camera = scene_.registry.get<Transform>(scene_.camera);
        f64quat const    into   = glm::inverse(frame.rotation);
        f64vec3 const    eye    = into * (camera.position - frame.origin);
        f64vec3 const    target = eye + into * forward(camera.rotation) * 10.0;
        f64vec3 const    up     = into * (camera.rotation * f64vec3{0.0, 1.0, 0.0});

        return scenario::Camera{.position = rounded(eye, 4.0), .target = rounded(target, 4.0),
                                .up = rounded(up, 6.0)};
    }
}
