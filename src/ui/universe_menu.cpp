#include "core/pch.hpp"

#include "ui/universe_menu.hpp"

#include <algorithm>

#include <imgui.h>

namespace encke
{
    namespace
    {
        constexpr f32 kWidth      = 560.0f;
        constexpr f32 kListHeight = 280.0f;

        constexpr ImVec4 kTrouble{1.0f, 0.62f, 0.25f, 1.0f};

        void text(string const& what)
        {
            ImGui::TextUnformatted(what.data(), what.data() + what.size());
        }

        void trouble(string const& what)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, kTrouble);
            ImGui::PushTextWrapPos(0.0f);
            text(what);
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();
        }
    }

    void UniverseMenu::show(vector<mods::Save> saves)
    {
        open_  = true;
        saves_ = std::move(saves);
        message_.clear();
        deleting_.clear();
    }

    void UniverseMenu::hide()
    {
        open_ = false;
    }

    optional<UniverseMenu::Request> UniverseMenu::draw(optional<Playing> const& playing)
    {
        using Kind = Request::Kind;
        if (!open_)
        {
            return nullopt;
        }

        optional<Request> request;
        ImVec2 const      middle = ImGui::GetMainViewport()->GetCenter();
        ImGui::SetNextWindowPos(middle, ImGuiCond_Always, ImVec2{0.5f, 0.5f});
        ImGui::SetNextWindowSize(ImVec2{kWidth, 0.0f});
        constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;
        if (ImGui::Begin("Encke", nullptr, kFlags))
        {
            if (playing.has_value())
            {
                text("Playing " + string{playing->name});
                if (ImGui::Button("Resume"))
                {
                    request = Request{.kind = Kind::Resume, .folder = {}, .older = 0, .name = {}};
                }
                ImGui::SameLine();
                if (ImGui::Button("Save"))
                {
                    request = Request{.kind = Kind::Save, .folder = {}, .older = 0, .name = {}};
                }
                ImGui::SameLine();
                if (ImGui::Button("Save and quit"))
                {
                    request = Request{.kind = Kind::Quit, .folder = {}, .older = 0, .name = {}};
                }
            }
            else
            {
                // The last one played that can be loaded.
                auto const last = std::ranges::find_if(
                    saves_, [](mods::Save const& save) { return save.older == 0 && save.problem.empty(); });
                ImGui::BeginDisabled(last == saves_.end());
                string const label = last == saves_.end() ? "Continue" : "Continue " + last->name + "###continue";
                if (ImGui::Button(label.c_str()))
                {
                    request = Request{.kind = Kind::Load, .folder = last->folder, .older = 0, .name = {}};
                }
                ImGui::EndDisabled();
                ImGui::SameLine();
                if (ImGui::Button("Quit"))
                {
                    request = Request{.kind = Kind::Quit, .folder = {}, .older = 0, .name = {}};
                }
            }
            if (!message_.empty())
            {
                if (wrong_)
                {
                    trouble(message_);
                }
                else
                {
                    text(message_);
                }
            }

            ImGui::SeparatorText("New universe");
            bool const entered = ImGui::InputTextWithHint("##name", "Name", name_.data(), name_.size(),
                                                          ImGuiInputTextFlags_EnterReturnsTrue);
            ImGui::SameLine();
            ImGui::BeginDisabled(name_[0] == '\0');
            if (ImGui::Button("Create") || (entered && name_[0] != '\0'))
            {
                request = Request{.kind = Kind::New, .folder = {}, .older = 0, .name = string{name_.data()}};
            }
            ImGui::EndDisabled();

            if (!saves_.empty())
            {
                ImGui::SeparatorText("Universes");
                if (optional<Request> const asked = draw_universes(playing))
                {
                    request = asked;
                }
            }
        }
        ImGui::End();

        if (request.has_value() && request->kind == Kind::New)
        {
            name_.fill('\0');
        }
        return request;
    }

    optional<UniverseMenu::Request> UniverseMenu::draw_universes(optional<Playing> const& playing)
    {
        using Kind = Request::Kind;
        optional<Request> request;
        ImGui::BeginChild("universes", ImVec2{0.0f, kListHeight});
        for (size_t first = 0; first < saves_.size();)
        {
            // One universe: its saves are together, the last first.
            size_t end = first + 1;
            while (end < saves_.size() && saves_[end].folder == saves_[first].folder)
            {
                ++end;
            }
            mods::Save const& save = saves_[first];
            bool const        here = playing.has_value() && playing->folder == save.folder;
            ImGui::PushID(save.folder.c_str());

            // Loading the one being played goes back to its last save.
            auto const load = [&](mods::Save const& from, char const* label) {
                ImGui::PushID(from.older);
                ImGui::BeginDisabled(!from.problem.empty());
                if (ImGui::Button(label))
                {
                    request = Request{.kind = Kind::Load, .folder = from.folder, .older = from.older, .name = {}};
                }
                ImGui::EndDisabled();
                ImGui::PopID();
            };
            load(save, here ? "Go back to save" : "Load");
            ImGui::SameLine();
            text(save.name + "   " + save.when);
            if (!here)
            {
                ImGui::SameLine();
                bool const sure = deleting_ == save.folder;
                if (ImGui::SmallButton(sure ? "Delete for good###delete" : "Delete###delete"))
                {
                    if (sure)
                    {
                        request = Request{.kind = Kind::Delete, .folder = save.folder, .older = 0, .name = {}};
                    }
                    deleting_ = sure ? string{} : save.folder;
                }
            }
            if (!save.problem.empty())
            {
                trouble(save.problem);
            }
            if (!save.note.empty())
            {
                trouble(save.note);
            }
            if (end > first + 1 && ImGui::TreeNode("Older saves"))
            {
                for (size_t index = first + 1; index < end; ++index)
                {
                    load(saves_[index], "Load");
                    ImGui::SameLine();
                    text(saves_[index].when);
                    if (!saves_[index].problem.empty())
                    {
                        trouble(saves_[index].problem);
                    }
                }
                ImGui::TreePop();
            }
            ImGui::PopID();
            first = end;
        }
        ImGui::EndChild();
        return request;
    }
}
