/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** FieldEditor
*/

#include "FieldEditor.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "AssetChoices.hpp"
#include "BoneField.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/type/Field.hpp"
#include "aylo/ecs/type/String.hpp"
#include "aylo/ecs/type/TypeInfo.hpp"
#include "aylo/ecs/world/World.hpp"
#include "core/asset/AssetFiles.hpp"
#include "core/asset/AssetId.hpp"
#include "editor/anim/Bones.hpp"
#include "editor/gui/Text.hpp"
#include "editor/gui/Theme.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/capsule/NodeReference.hpp"
#include "plugins/graphics/TextureAssets.hpp"
#include "plugins/particle/ParticleEffectAssets.hpp"

namespace aylo::editor::panels {

namespace {
constexpr float kDragSpeed = 0.1F;      ///< How much a float changes per pixel of a drag.
constexpr float kBoneShare = 0.6F;      ///< The part of the width the list of a bone takes.
constexpr std::size_t kTextRoom = 256;  ///< How many more characters a text box takes than its text has.
constexpr std::array<std::string_view, 5> kImageExtensions{".png", ".jpg", ".jpeg", ".bmp", ".tga"};

/// @brief The bytes of one value of a field, copied out of the value so a widget can change them.
using Scratch = std::array<std::byte, 256>;

/// @brief Shows a line of text.
void line(const std::string& text) { ImGui::TextUnformatted(text.c_str()); }

/// @brief Shows an integer of type @p type, held in @p value.
bool editInteger(const char* label, ecs::FieldType type, void* value) {
    switch (type) {
        case ecs::FieldType::kI8:
            return ImGui::DragScalar(label, ImGuiDataType_S8, value);
        case ecs::FieldType::kI16:
            return ImGui::DragScalar(label, ImGuiDataType_S16, value);
        case ecs::FieldType::kI32:
            return ImGui::DragScalar(label, ImGuiDataType_S32, value);
        case ecs::FieldType::kI64:
            return ImGui::DragScalar(label, ImGuiDataType_S64, value);
        case ecs::FieldType::kU8:
            return ImGui::DragScalar(label, ImGuiDataType_U8, value);
        case ecs::FieldType::kU16:
            return ImGui::DragScalar(label, ImGuiDataType_U16, value);
        case ecs::FieldType::kU32:
            return ImGui::DragScalar(label, ImGuiDataType_U32, value);
        case ecs::FieldType::kU64:
            return ImGui::DragScalar(label, ImGuiDataType_U64, value);
        default:
            return false;
    }
}

/// @return The path an asset id was read from, if the capsules know it.
std::string assetLabel(const ecs::World& world, std::uint64_t id) {
    if (id == 0) {
        return "(none)";
    }
    if (const auto* capsules = world.getResources().get<plugins::capsule::Capsules>()) {
        if (const std::string* path = capsules->findAssetPath(core::asset::AssetId{.value = id})) {
            return *path;
        }
    }
    if (const auto* effects = world.getResources().get<plugins::particle::ParticleEffectAssets>()) {
        if (const auto* entry = effects->getEntry(core::asset::AssetId{.value = id})) {
            return entry->path;  // a particle effect, known by the name a script gave it
        }
    }
    return std::format("{:016x}", id);
}

/// @brief Puts the asset file @p path in an asset field, @p value, loading it first when it is an image.
void assignAsset(ecs::World& world, const std::string& path, std::byte* value) {
    core::asset::AssetId asset = core::asset::AssetId::fromPath(path);
    std::string extension = std::filesystem::path{path}.extension().string();
    std::ranges::transform(extension, extension.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    auto textures = world.getResources().getMut<plugins::graphics::TextureAssets>();
    if (textures && std::ranges::find(kImageExtensions, extension) != kImageExtensions.end()) {
        asset = textures->load(path);  // queued: the renderer gets it before the next frame is drawn
    }
    if (auto capsules = world.getResources().getMut<plugins::capsule::Capsules>()) {
        capsules->rememberAssetPath(asset, path);  // so a saved scene names it by its path
    }
    std::memcpy(value, &asset.value, sizeof(asset.value));
}

/// @brief Shows the asset field @p name as the list of the files it can hold (findAssetChoices()).
/// @return The one the user picked, empty for none.
std::optional<std::string> pickAsset(const ecs::World& world, const char* label, std::string_view name,
                                     std::uint64_t id) {
    std::optional<std::string> picked;
    const std::string shown = assetLabel(world, id);
    if (!ImGui::BeginCombo(label, shown.c_str())) {
        return picked;
    }
    if (ImGui::Selectable("(none)", id == 0)) {
        picked.emplace();
    }
    if (const auto* directory = world.getResources().get<plugins::AssetDirectory>()) {
        for (const std::string& choice : findAssetChoices(directory->path, name)) {
            if (ImGui::Selectable(choice.c_str(), core::asset::AssetId::fromPath(choice).value == id)) {
                picked = choice;
            }
        }
    }
    ImGui::EndCombo();
    return picked;
}

/// @brief Shows an asset field, and takes a file picked in a list or dropped from the Assets panel.
/// @param name The name of the field, which tells the files it can hold.
bool editAsset(ecs::World& world, const char* label, std::string_view name, std::byte* value) {
    std::uint64_t id = 0;
    std::memcpy(&id, value, sizeof(id));
    std::optional<std::string> picked;
    if (isFileField(name)) {
        picked = pickAsset(world, label, name, id);
    } else {
        ImGui::Selectable(std::format("{}: {}", label, assetLabel(world, id)).c_str(), false);
    }
    if (std::optional<std::string> dropped = droppedAsset()) {
        picked = std::move(dropped);
    }
    if (!picked) {
        return false;
    }
    if (picked->empty()) {
        std::memset(value, 0, sizeof(id));
    } else {
        assignAsset(world, *picked, value);
    }
    return true;
}

/// @return What an entity field of a node of @p capsule shows: the path of the node it names, "(none)", or "(missing)"
/// for a node the capsule does not have.
std::string referenceLabel(const plugins::capsule::Capsule& capsule, ecs::Entity held) {
    if (held.isNull()) {
        return "(none)";
    }
    const std::optional<std::uint32_t> node = plugins::capsule::referencedNode(held, capsule.getId());
    if (!node || *node >= capsule.getNodes().size()) {
        return "(missing)";
    }
    return capsule.getNodePath(*node);
}

/// @brief Shows an entity field of a node of @p capsule: the node it names, a list of every node, a node dropped from
/// the Hierarchy.
bool editNodeReference(const plugins::capsule::Capsule& capsule, const char* label, std::byte* value) {
    ecs::Entity held;
    std::memcpy(&held, value, sizeof(held));
    std::optional<ecs::Entity> picked;
    if (ImGui::BeginCombo(label, referenceLabel(capsule, held).c_str())) {
        if (ImGui::Selectable("(none)", held.isNull())) {
            picked = ecs::Entity{};
        }
        for (std::size_t node = 0; node < capsule.getNodes().size(); ++node) {
            const ecs::Entity reference =
                plugins::capsule::makeNodeReference(capsule.getId(), static_cast<std::uint32_t>(node));
            if (ImGui::Selectable(capsule.getNodePath(node).c_str(), reference == held)) {
                picked = reference;
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kNodePayload);
            payload != nullptr && payload->DataSize == sizeof(std::uint32_t)) {
            std::uint32_t node = 0;
            std::memcpy(&node, payload->Data, sizeof(node));
            picked = plugins::capsule::makeNodeReference(capsule.getId(), node);
        }
        ImGui::EndDragDropTarget();
    }
    if (!picked || *picked == held) {
        return false;
    }
    std::memcpy(value, &*picked, sizeof(*picked));
    return true;
}

/// @brief Shows the value of a field with the widget of its type.
/// @param name The name of its field, which tells the files an asset field can hold.
/// @param value Where the value is: the widget changes it in place.
/// @return Whether the user changed it.
bool editValue(ecs::World& world, const char* label, std::string_view name, ecs::FieldType type, std::byte* value,
               const plugins::capsule::Capsule* capsule) {
    // The widgets of ImGui take the typed pointer of the value; the scratch bytes are aligned for any field type.
    // NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast)
    switch (type) {
        case ecs::FieldType::kBool:
            return ImGui::Checkbox(label, reinterpret_cast<bool*>(value));
        case ecs::FieldType::kF32:
            return ImGui::DragFloat(label, reinterpret_cast<float*>(value), kDragSpeed);
        case ecs::FieldType::kF64:
            return ImGui::DragScalar(label, ImGuiDataType_Double, value, kDragSpeed);
        case ecs::FieldType::kVec2:
            return ImGui::DragFloat2(label, reinterpret_cast<float*>(value), kDragSpeed);
        case ecs::FieldType::kVec3:
            return ImGui::DragFloat3(label, reinterpret_cast<float*>(value), kDragSpeed);
        case ecs::FieldType::kVec4:
            return ImGui::DragFloat4(label, reinterpret_cast<float*>(value), kDragSpeed);
        case ecs::FieldType::kEntity: {
            if (capsule != nullptr) {
                return editNodeReference(*capsule, label, value);
            }
            ecs::Entity target;
            std::memcpy(&target, value, sizeof(target));
            line(std::format("{}: {}", label, target.isNull() ? "null" : std::format("#{}", target.getIndex())));
            return false;
        }
        case ecs::FieldType::kAssetId:
            return editAsset(world, label, name, value);
        case ecs::FieldType::kString: {
            ecs::String text;
            std::memcpy(&text, value, sizeof(text));
            std::array<char, ecs::String::kCapacity + 1> buffer{};
            std::memcpy(buffer.data(), text.view().data(), text.size());
            if (!ImGui::InputText(label, buffer.data(), buffer.size())) {
                return false;
            }
            text.assign(buffer.data());
            std::memcpy(value, &text, sizeof(text));
            return true;
        }
        case ecs::FieldType::kText:
            return false;  // The bytes of a text are shown whole, by the list that holds them.
        default:
            return editInteger(label, type, value);
    }
    // NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast)
}

/// @brief Shows an enum field as the list of its names (ecs::FieldInfo::enumNames).
/// @param value Where the value is: an unsigned integer of 1, 2 or 4 bytes.
/// @return Whether the user picked another name; false, with the number shown, for any other integer type.
bool editEnum(const char* label, const ecs::FieldInfo& field, std::byte* value) {
    std::uint32_t current = 0;
    switch (field.type) {
        case ecs::FieldType::kU8: {
            std::uint8_t narrow = 0;
            std::memcpy(&narrow, value, sizeof(narrow));
            current = narrow;
            break;
        }
        case ecs::FieldType::kU16: {
            std::uint16_t narrow = 0;
            std::memcpy(&narrow, value, sizeof(narrow));
            current = narrow;
            break;
        }
        case ecs::FieldType::kU32:
            std::memcpy(&current, value, sizeof(current));
            break;
        default:
            return editInteger(label, field.type, value);
    }
    const std::string preview = current < field.enumNames.size()
                                    ? std::string{*std::next(field.enumNames.begin(), current)}
                                    : std::to_string(current);
    if (!ImGui::BeginCombo(label, preview.c_str())) {
        return false;
    }
    bool changed = false;
    std::uint32_t index = 0;
    for (const std::string_view enumName : field.enumNames) {
        const std::string name{enumName};
        if (ImGui::Selectable(name.c_str(), index == current) && index != current) {
            current = index;
            changed = true;
        }
        ++index;
    }
    ImGui::EndCombo();
    if (changed) {
        // Written back at the width it was read at.
        if (field.type == ecs::FieldType::kU8) {
            const auto narrow = static_cast<std::uint8_t>(current);
            std::memcpy(value, &narrow, sizeof(narrow));
        } else if (field.type == ecs::FieldType::kU16) {
            const auto narrow = static_cast<std::uint16_t>(current);
            std::memcpy(value, &narrow, sizeof(narrow));
        } else {
            std::memcpy(value, &current, sizeof(current));
        }
    }
    return changed;
}

/// @brief Shows one value of a field (an enum by its names), in place.
bool editOne(ecs::World& world, const ecs::FieldInfo& field, const char* label, std::byte* value,
             const plugins::capsule::Capsule* capsule) {
    return field.enumNames.empty() ? editValue(world, label, field.name, field.type, value, capsule)
                                   : editEnum(label, field, value);
}

/// @brief Shows a text list field (`std::string`) as a text box.
bool editText(const ecs::FieldInfo& field, std::span<std::byte> value) {
    void* list = value.subspan(field.offset).data();
    const std::span<const std::byte> elements = field.list->elements(list);
    std::vector<char> buffer(elements.size() + kTextRoom, '\0');
    std::memcpy(buffer.data(), elements.data(), elements.size());
    if (!ImGui::InputText(field.name.c_str(), buffer.data(), buffer.size())) {
        return false;
    }
    field.list->assign(list, std::as_bytes(std::span{buffer.data(), std::strlen(buffer.data())}));
    return true;
}

/// @brief The menu of the field shown last, that resets it to what it is in @p base; none if @p base is empty.
/// @return Whether the user reset it.
bool resetMenu(const ecs::FieldInfo& field, std::span<std::byte> value, std::span<const std::byte> base) {
    if (base.empty() || !ImGui::BeginPopupContextItem("##field")) {
        return false;
    }
    const bool reset = ImGui::MenuItem(std::format("Reset {}", field.name).c_str());
    if (reset) {
        copyField(field, value, base);
    }
    ImGui::EndPopup();
    return reset;
}

/// @brief Shows a list field: each item with the widget of its type, with buttons to move it up or down or remove it,
/// and one to add an item at the end (the type's zero value: 0, false, "", none).
bool editList(ecs::World& world, const ecs::FieldInfo& field, std::span<std::byte> value,
              const plugins::capsule::Capsule* capsule, std::span<const std::byte> base) {
    if (field.type == ecs::FieldType::kText) {
        const bool edited = editText(field, value);
        return resetMenu(field, value, base) || edited;
    }
    void* list = value.subspan(field.offset).data();
    const std::size_t size = ecs::getFieldLayout(field.type).size;
    const std::span<const std::byte> elements = field.list->elements(list);
    std::vector<std::byte> items{elements.begin(), elements.end()};
    const std::size_t count = items.size() / size;
    const bool open = ImGui::TreeNode(std::format("{} [{}]###{}", field.name, count, field.name).c_str());
    if (resetMenu(field, value, base)) {
        if (open) {
            ImGui::TreePop();
        }
        return true;
    }
    if (!open) {
        return false;
    }
    bool changed = false;
    std::optional<std::size_t> removed;
    std::optional<std::pair<std::size_t, std::size_t>> swapped;
    for (std::size_t item = 0; item < count; ++item) {
        ImGui::PushID(static_cast<int>(item));
        if (ImGui::SmallButton("^") && item > 0) {
            swapped = std::pair{item - 1, item};
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("v") && item + 1 < count) {
            swapped = std::pair{item, item + 1};
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("x")) {
            removed = item;
        }
        ImGui::SameLine();
        alignas(std::max_align_t) Scratch scratch{};
        std::memcpy(scratch.data(), std::span{items}.subspan(item * size, size).data(), size);
        const std::string label = std::format("[{}]", item);
        if (editOne(world, field, label.c_str(), scratch.data(), capsule)) {
            std::memcpy(std::span{items}.subspan(item * size, size).data(), scratch.data(), size);
            changed = true;
        }
        ImGui::PopID();
    }
    if (ImGui::SmallButton("+ Add")) {
        items.resize(items.size() + size);  // zero bytes: the zero value of every type a list holds
        changed = true;
    }
    ImGui::TreePop();
    if (swapped) {
        std::swap_ranges(std::next(items.begin(), static_cast<std::ptrdiff_t>(swapped->first * size)),
                         std::next(items.begin(), static_cast<std::ptrdiff_t>((swapped->first + 1) * size)),
                         std::next(items.begin(), static_cast<std::ptrdiff_t>(swapped->second * size)));
        changed = true;
    }
    if (removed) {
        const auto from = std::next(items.begin(), static_cast<std::ptrdiff_t>(*removed * size));
        items.erase(from, std::next(from, static_cast<std::ptrdiff_t>(size)));
        changed = true;
    }
    if (changed) {
        field.list->assign(list, items);
    }
    return changed;
}

/// @return What the bone @p bone is called: its name in @p bones, the one the capsule it was read from gave, or its id.
std::string boneLabel(const ecs::World& world, std::span<const std::string> bones, core::asset::AssetId bone) {
    if (std::string name = anim::boneNameOf(bones, bone); !name.empty()) {
        return name;
    }
    return assetLabel(world, bone.value);
}

/// @brief Shows the bones an animator exposes by their names, each picked in the list of the bones of its skeleton,
/// with a button to remove it, and a list to add one.
/// @param field Animator::exposedBones, in @p value.
bool editExposedBones(ecs::World& world, const ecs::FieldInfo& field, std::span<std::byte> value,
                      std::span<const std::byte> base, BoneSearch& search) {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): the caller's bytes are a live aylo.Animator
    auto& animator = *reinterpret_cast<plugins::animation::Animator*>(value.data());
    std::vector<core::asset::AssetId>& exposed = animator.exposedBones;
    const bool open = ImGui::TreeNode(std::format("{} [{}]###{}", field.name, exposed.size(), field.name).c_str());
    bool changed = resetMenu(field, value, base);
    if (!open) {
        return changed;
    }
    const std::vector<std::string> bones = anim::boneNamesOf(world, animator.skeleton);
    std::optional<std::size_t> removed;
    for (std::size_t item = 0; item < exposed.size(); ++item) {
        ImGui::PushID(static_cast<int>(item));
        if (ImGui::SmallButton("x")) {
            removed = item;
        }
        ImGui::SameLine();
        const std::string shown = boneLabel(world, bones, exposed.at(item));
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * kBoneShare);
        if (const auto picked = pickBone("##bone", shown, bones, search)) {
            exposed.at(item) = anim::chooseBone(world, *picked);
            changed = true;
        }
        if (!bones.empty() && anim::boneNameOf(bones, exposed.at(item)).empty()) {
            ImGui::SameLine();
            gui::textTone("not in the model", gui::Tone::kWarning);
        }
        ImGui::PopID();
    }
    if (bones.empty()) {
        gui::textDisabled("Give it a skeleton to pick the bones of");
    } else {
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * kBoneShare);
        if (const auto picked = pickBone("##addBone", "+ Add a bone", bones, search)) {
            const core::asset::AssetId bone = anim::chooseBone(world, *picked);
            if (std::ranges::find(exposed, bone) == exposed.end()) {
                exposed.push_back(bone);
                changed = true;
            }
        }
    }
    if (removed) {
        exposed.erase(std::next(exposed.begin(), static_cast<std::ptrdiff_t>(*removed)));
        changed = true;
    }
    ImGui::TreePop();
    return changed;
}
}  // namespace

std::optional<std::string> draggedAsset() {
    const ImGuiPayload* held = ImGui::GetDragDropPayload();
    if (held == nullptr || !held->IsDataType(kAssetPayload)) {
        return std::nullopt;
    }
    return core::asset::normalizePath(std::filesystem::path{
        std::string{static_cast<const char*>(held->Data), static_cast<std::size_t>(held->DataSize)}});
}

std::optional<std::string> droppedAsset() {
    std::optional<std::string> dropped;
    if (ImGui::BeginDragDropTarget()) {
        if (ImGui::AcceptDragDropPayload(kAssetPayload) != nullptr) {
            dropped = draggedAsset();
        }
        ImGui::EndDragDropTarget();
    }
    return dropped;
}

DefaultValue::DefaultValue(const ecs::TypeInfo& type)
    : _type{&type}, _storage(((type.size + sizeof(std::max_align_t) - 1) / sizeof(std::max_align_t)) + 1) {
    assert(type.alignment <= alignof(std::max_align_t));
    if (_type->hooks.construct != nullptr) {
        _type->hooks.construct(_storage.data(), _type->hooks.context);
    }
}

DefaultValue::~DefaultValue() {
    if (_type->hooks.destruct != nullptr) {
        _type->hooks.destruct(_storage.data(), _type->hooks.context);
    }
}

std::span<const std::byte> DefaultValue::getBytes() const noexcept {
    return std::as_bytes(std::span{_storage}).first(_type->size);
}

void copyField(const ecs::FieldInfo& field, std::span<std::byte> target, std::span<const std::byte> source) {
    if (field.list != nullptr) {
        const std::span<const std::byte> elements = field.list->elements(source.subspan(field.offset).data());
        field.list->assign(target.subspan(field.offset).data(), elements);
        return;
    }
    const std::size_t size = static_cast<std::size_t>(ecs::getFieldLayout(field.type).size) * field.count;
    std::ranges::copy(source.subspan(field.offset, size), target.subspan(field.offset, size).begin());
}

bool isHiddenComponent(std::string_view name, bool inScene) noexcept {
    if (name == "aylo.Parent" || name == "aylo.Children" || name == "aylo.CapsuleInstance" || name == "aylo.Disabled") {
        return true;
    }
    return inScene && (name == "aylo.Name" || name == "aylo.GlobalTransform2D");
}

ValueCopy::ValueCopy(const ecs::TypeInfo& type, std::span<const std::byte> source)
    : _type{&type}, _storage(((type.size + sizeof(std::max_align_t) - 1) / sizeof(std::max_align_t)) + 1) {
    assert(type.alignment <= alignof(std::max_align_t));
    if (_type->hooks.copy != nullptr) {
        _type->hooks.copy(_storage.data(), source.data(), _type->hooks.context);
    } else {
        std::memcpy(_storage.data(), source.data(), std::min(source.size(), _type->size));
    }
}

ValueCopy::~ValueCopy() {
    if (_type->hooks.destruct != nullptr) {
        _type->hooks.destruct(_storage.data(), _type->hooks.context);
    }
}

std::span<std::byte> ValueCopy::getBytes() noexcept {
    return std::as_writable_bytes(std::span{_storage}).first(_type->size);
}

void assignValue(const ecs::TypeInfo& type, std::span<std::byte> target, std::span<const std::byte> source) {
    if (type.hooks.copy == nullptr) {
        std::memcpy(target.data(), source.data(), std::min(target.size(), source.size()));
        return;
    }
    ValueCopy copy{type, source};  // copied first: if copying throws, the target keeps its value
    if (type.hooks.destruct != nullptr) {
        type.hooks.destruct(target.data(), type.hooks.context);
    }
    if (type.hooks.move != nullptr) {
        type.hooks.move(target.data(), copy.getBytes().data(), type.hooks.context);
    } else {
        type.hooks.copy(target.data(), copy.getBytes().data(), type.hooks.context);
    }
}

bool editFields(ecs::World& world, const ecs::TypeInfo& type, std::span<std::byte> value,
                const plugins::capsule::Capsule* capsule, std::span<const std::byte> base, BoneSearch* search) {
    bool changed = false;
    for (const ecs::FieldInfo& field : type.fields) {
        if (field.list != nullptr) {
            ImGui::PushID(field.name.c_str());
            const bool bones = search != nullptr && type.name == "aylo.Animator" && field.name == "exposedBones";
            changed = (bones ? editExposedBones(world, field, value, base, *search)
                             : editList(world, field, value, capsule, base)) ||
                      changed;
            ImGui::PopID();
            continue;
        }
        const std::uint32_t size = ecs::getFieldLayout(field.type).size;
        for (std::uint32_t element = 0; element < field.count; ++element) {
            const std::string label = field.count > 1 ? std::format("{}[{}]", field.name, element) : field.name;
            const std::size_t offset = field.offset + (static_cast<std::size_t>(element) * size);
            alignas(std::max_align_t) Scratch scratch{};
            std::memcpy(scratch.data(), value.subspan(offset, size).data(), size);
            ImGui::PushID(static_cast<int>(offset));
            const bool edited = editOne(world, field, label.c_str(), scratch.data(), capsule);
            if (edited) {
                std::memcpy(value.subspan(offset, size).data(), scratch.data(), size);
                changed = true;
            }
            changed = resetMenu(field, value, base) || changed;
            ImGui::PopID();
        }
    }
    return changed;
}

}  // namespace aylo::editor::panels
