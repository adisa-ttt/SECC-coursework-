#include "ContainerExitRule.h"

bool ContainerExitRule::recordExit(const QString &containerId, qint64 seconds) {
    constexpr int windowSeconds = 60;
    constexpr int exitLimit = 3;

    for (auto it = exits.begin(); it != exits.end(); ) {
        auto &times = it.value();
        times.removeIf([seconds](qint64 time) {
            return time < seconds - windowSeconds || time > seconds;
        });
        if (times.isEmpty()) {
            it = exits.erase(it);
        }
        else {
            ++it;
        }
    }
    auto &times = exits[containerId];
    times.append(seconds);
    if (times.size() < exitLimit) {
        return false;
    }
    exits.remove(containerId);
    return true;

}
