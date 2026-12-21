#include "ServiceParser.h"
#include <QCoreApplication>
#include <QDir>
#include <QJsonObject>
#include <QPluginLoader>

QList<ServiceParser *> loadParsers(QObject *owner, QStringList &errors) {
    QList<ServiceParser *> result;
    QDir dir(QCoreApplication::applicationDirPath() + "/secc-parsers");
    if (!dir.exists()) {
        dir.setPath(SECC_INSTALLED_PARSERS);
    }
    for (const auto &file : dir.entryInfoList({"*.so"}, QDir::Files, QDir::Name)) {
        auto *loader = new QPluginLoader(file.absoluteFilePath(), owner);

        if (loader->metaData().value("IID").toString() == SECC_PARSER_IID) {
            if (auto *parser = qobject_cast<ServiceParser *>(loader->instance())) {
                result.append(parser);
                continue;
            }
        }
        errors.append(file.fileName());
        delete loader;
    }
    return result;
}
