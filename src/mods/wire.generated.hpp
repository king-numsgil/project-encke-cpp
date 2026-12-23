#pragma once

// Written by managed/WireGen from managed/wire.json. Change that instead.

#include "core/types.hpp"

namespace encke::mods::wire
{
    // A hash of everything below but its comments: two builds with the same one agree on it all.
    inline constexpr u64 kVersion = 0x59e237c5a6fe9c1d;

    struct BootstrapArguments;
    struct DisplayInfo;
    struct ShipData;
    struct DrawCommand;
    struct DisplayFrame;
    struct ClientFrame;
    struct EngineApi;
    struct ManagedApi;

    // How serious a log line is.
    enum class LogLevel : i32
    {
        // What happened, for whoever reads the log.
        Info = 0,
        // Something is off, and the game carries on.
        Warn = 1,
        // Something failed.
        Error = 2,
    };

    // What a DrawCommand draws.
    enum class DrawKind : i32
    {
        // From x0, y0 to x1, y1, size wide.
        Line = 0,
        // Filled, x0, y0 its top left and x1, y1 its bottom right.
        Rectangle = 1,
        // A rectangle's edge, size wide, all of it inside.
        Outline = 2,
        // About x0, y0, of radius x1, size wide, from one angle to another.
        Arc = 3,
        // One line, size high, its top at y0 and x0 where align says.
        Text = 4,
    };

    // Which part of a line of text its x is.
    enum class TextAlign : i32
    {
        // Its left end.
        Left = 0,
        // Its middle.
        Centre = 1,
        // Its right end.
        Right = 2,
    };

    // What the engine hands to ModHost's Bootstrap, the one method it looks up by name.
    struct BootstrapArguments
    {
        // kVersion as the engine was built with it. First, and checked before anything after it is
        // read.
        u64 version;
        // Copied; it need not outlive the call.
        EngineApi const* engine;
        // Filled in before any mod is loaded, even if loading one then fails.
        ManagedApi* managed;
        // The folder with a folder for each mod. UTF-8, not terminated; read during the call.
        char const* mods_path;
        // In bytes.
        i32 mods_path_length;
    };
    static_assert(sizeof(BootstrapArguments) == 40);
    static_assert(offsetof(BootstrapArguments, version) == 0);
    static_assert(offsetof(BootstrapArguments, engine) == 8);
    static_assert(offsetof(BootstrapArguments, managed) == 16);
    static_assert(offsetof(BootstrapArguments, mods_path) == 24);
    static_assert(offsetof(BootstrapArguments, mods_path_length) == 32);

    // One of the ship's displays.
    struct DisplayInfo
    {
        // The screen its model names, such as MFD_C. Not terminated; read during the call.
        char const* name;
        // In bytes.
        i32 name_length;
        // In a display's units, of which it is 512 high whatever its resolution.
        f32 width;
        // In the same units: 512.
        f32 height;
    };
    static_assert(sizeof(DisplayInfo) == 24);
    static_assert(offsetof(DisplayInfo, name) == 0);
    static_assert(offsetof(DisplayInfo, name_length) == 8);
    static_assert(offsetof(DisplayInfo, width) == 12);
    static_assert(offsetof(DisplayInfo, height) == 16);

    // What a ship's instruments read.
    struct ShipData
    {
        // Metres above the nearest body's radius.
        f64 altitude;
        // Metres a second.
        f64 speed;
        // Metres a second, away from that body.
        f64 vertical_speed;
        // -1 to 1, astern to ahead.
        f64 throttle;
        // What the engines give, in g.
        f64 engine_g;
        // Degrees a second, nose up.
        f64 pitch_rate;
        // Degrees a second, nose right.
        f64 yaw_rate;
        // Degrees a second, right side down.
        f64 roll_rate;
        // The main drive may go to its boosted thrust.
        bool boost;
        // Flight assist is on.
        bool assist;
    };
    static_assert(sizeof(ShipData) == 72);
    static_assert(offsetof(ShipData, altitude) == 0);
    static_assert(offsetof(ShipData, speed) == 8);
    static_assert(offsetof(ShipData, vertical_speed) == 16);
    static_assert(offsetof(ShipData, throttle) == 24);
    static_assert(offsetof(ShipData, engine_g) == 32);
    static_assert(offsetof(ShipData, pitch_rate) == 40);
    static_assert(offsetof(ShipData, yaw_rate) == 48);
    static_assert(offsetof(ShipData, roll_rate) == 56);
    static_assert(offsetof(ShipData, boost) == 64);
    static_assert(offsetof(ShipData, assist) == 65);

    // One shape or line of text on a display. Lengths and positions are in the display's units, x
    // to the right and y down from its top left.
    struct DrawCommand
    {
        // Which says what the rest mean.
        DrawKind kind;
        // sRGB, red in the lowest byte, then green, blue and alpha.
        u32 colour;
        // See DrawKind.
        f32 x0;
        // See DrawKind.
        f32 y0;
        // See DrawKind.
        f32 x1;
        // See DrawKind.
        f32 y1;
        // A line's width, or a text's height.
        f32 size;
        // An arc's start, degrees clockwise from up.
        f32 from;
        // An arc's end, likewise.
        f32 to;
        // Of text.
        TextAlign align;
        // Where its text starts in the display's text, in bytes.
        i32 text_start;
        // In bytes.
        i32 text_length;
    };
    static_assert(sizeof(DrawCommand) == 48);
    static_assert(offsetof(DrawCommand, kind) == 0);
    static_assert(offsetof(DrawCommand, colour) == 4);
    static_assert(offsetof(DrawCommand, x0) == 8);
    static_assert(offsetof(DrawCommand, y0) == 12);
    static_assert(offsetof(DrawCommand, x1) == 16);
    static_assert(offsetof(DrawCommand, y1) == 20);
    static_assert(offsetof(DrawCommand, size) == 24);
    static_assert(offsetof(DrawCommand, from) == 28);
    static_assert(offsetof(DrawCommand, to) == 32);
    static_assert(offsetof(DrawCommand, align) == 36);
    static_assert(offsetof(DrawCommand, text_start) == 40);
    static_assert(offsetof(DrawCommand, text_length) == 44);

    // A display for one frame: what the pilot asked of it, and, filled in by .NET, what to draw.
    struct DisplayFrame
    {
        // In the order to draw them. .NET's, and valid until its next frame.
        DrawCommand const* commands;
        // Every text of the display, one after another. As commands.
        char const* text;
        // How many commands.
        i32 command_count;
        // In bytes.
        i32 text_length;
        // The colour behind it all, as DrawCommand's.
        u32 back;
        // From the engine: how many pages on to go before drawing.
        i32 next_page;
    };
    static_assert(sizeof(DisplayFrame) == 32);
    static_assert(offsetof(DisplayFrame, commands) == 0);
    static_assert(offsetof(DisplayFrame, text) == 8);
    static_assert(offsetof(DisplayFrame, command_count) == 16);
    static_assert(offsetof(DisplayFrame, text_length) == 20);
    static_assert(offsetof(DisplayFrame, back) == 24);
    static_assert(offsetof(DisplayFrame, next_page) == 28);

    // One frame of the mods' client half.
    struct ClientFrame
    {
        // The ship as it is now, for what moves.
        ShipData const* live;
        // The same a moment ago, for numbers to read.
        ShipData const* held;
        // One for each DisplayInfo, in their order.
        DisplayFrame* displays;
        // How many displays.
        i32 display_count;
    };
    static_assert(sizeof(ClientFrame) == 32);
    static_assert(offsetof(ClientFrame, live) == 0);
    static_assert(offsetof(ClientFrame, held) == 8);
    static_assert(offsetof(ClientFrame, displays) == 16);
    static_assert(offsetof(ClientFrame, display_count) == 24);

    // What .NET may call in the engine. Main thread only unless a function says otherwise.
    struct EngineApi
    {
        // One line in the engine's log. Any thread.
        void (*log)(LogLevel level, char const* text, i32 length) noexcept;
        // All that .NET knows of an exception that is about to stop the game, for the crash report.
        // It is in the log already.
        void (*fault)(char const* text, i32 length) noexcept;
    };
    static_assert(sizeof(EngineApi) == 16);
    static_assert(offsetof(EngineApi, log) == 0);
    static_assert(offsetof(EngineApi, fault) == 8);

    // What the engine may call in .NET, from the main thread.
    struct ManagedApi
    {
        // Starts the mods' client half, once the engine can draw. Never on a server. Returns 0, or
        // -1 if a mod threw, having called fault.
        i32 (*client_start)(DisplayInfo const* displays, i32 count) noexcept;
        // Draws every display's page. Returns 0, or -1 if one threw, having called fault: the game
        // stops then.
        i32 (*client_frame)(ClientFrame const* frame) noexcept;
        // Every display back to the page it started with, between two scenarios.
        void (*client_reset)() noexcept;
        // Tells every mod the game is ending, dependents first. The engine is still up. Returns 0,
        // or -1 if a mod threw, which is logged.
        i32 (*shutdown)() noexcept;
        // Ends the process through .NET's own shutdown. Does not return.
        void (*exit)(i32 code) noexcept;
    };
    static_assert(sizeof(ManagedApi) == 40);
    static_assert(offsetof(ManagedApi, client_start) == 0);
    static_assert(offsetof(ManagedApi, client_frame) == 8);
    static_assert(offsetof(ManagedApi, client_reset) == 16);
    static_assert(offsetof(ManagedApi, shutdown) == 24);
    static_assert(offsetof(ManagedApi, exit) == 32);
}
