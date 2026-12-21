#ifndef SERVICEPARSER_H
#define SERVICEPARSER_H

#include <QtPlugin>
#include <QStringList>
#include <QList>

struct ParsedLog {
    QString time, message, level;
};

class ServiceParser {
public:
    virtual ~ServiceParser() = default;
    virtual bool parse(const QString &id, const QString &line, ParsedLog &out) = 0;
};

#define SECC_PARSER_IID "org.secc.ServiceParser/1.0"
Q_DECLARE_INTERFACE(ServiceParser, SECC_PARSER_IID)

QList<ServiceParser *> loadParsers(QObject *owner, QStringList &errors);

#endif // SERVICEPARSER_H
