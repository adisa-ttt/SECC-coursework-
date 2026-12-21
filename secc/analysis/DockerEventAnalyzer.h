#ifndef DOCKEREVENTANALYZER_H
#define DOCKEREVENTANALYZER_H

#include "ContainerExitRule.h"
#include <QString>

struct DockerEvent;

struct AnalysisResult {
    QString level;
    QString message;
};

class DockerEventAnalyzer {
public:
    AnalysisResult analyze(const DockerEvent &event);

private:
    ContainerExitRule exitRule;
};

#endif // DOCKEREVENTANALYZER_H
