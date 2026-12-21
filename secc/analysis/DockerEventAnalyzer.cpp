#include "DockerEventAnalyzer.h"
#include "../collector/DockerEventCollector.h"
#include <QDateTime>

AnalysisResult DockerEventAnalyzer::analyze(const DockerEvent &event) {
    if (event.action == "oom") {
        return {"MEDIUM", event.message};
    }
    if (event.action == "health_status: unhealthy") {
        if (event.criticalService) {
            return {"HIGH", event.message + " — сервис отмечен как критичный"};
        }
        return {"MEDIUM", event.message};
    }
    if (event.action == "exec_start" && event.strictExec) {
        return {"MEDIUM", event.message + " — для этого контейнера включён контроль exec"};
    }
    if (event.action == "die") {//для счётчика берём только die.
        const auto time = QDateTime::fromString(event.time, Qt::ISODate);

        if (time.isValid() && exitRule.recordExit(event.containerId, time.toSecsSinceEpoch()))
            return {"MEDIUM", event.message + " — 3 завершения за 60 секунд"};
    }
    return {"INFO", event.message};
}
