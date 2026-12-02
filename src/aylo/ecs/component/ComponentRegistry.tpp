/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ComponentRegistry
*/

namespace aylo::ecs {
template <Component T>
ComponentInfo KindTraits<ComponentInfo>::make(const ComponentOptions& options) {
    ComponentInfo info = ComponentTraits<T>::makeInfo();
    info.storage = options.storage;
    info.type.presence = options.presence;
    info.type.replication = options.replication;
    info.interpolated = options.interpolated;
    return info;
}
}  // namespace aylo::ecs
