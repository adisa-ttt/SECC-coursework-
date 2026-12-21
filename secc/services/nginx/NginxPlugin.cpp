#include "analysis/ServiceParser.h"
#include "services/EventWindow.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

class NginxPlugin final : public QObject, public ServiceParser {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID SECC_PARSER_IID)
    Q_INTERFACES(ServiceParser)

public:
    bool parse(const QString &id, const QString &line, ParsedLog &out) override {
        const auto space = line.indexOf(' ');//Docker ставит время перед сообщением и отделяет его пробело
        if (space <= 0) return false;

        const QString body = line.mid(space + 1).trimmed();

        if (body.size() > 4 && body.at(4) == '/')//строка error_log начинается с даты ГГГГ/ММ/ДД
            return parseError(line.left(space), body, out);

        const bool json = body.startsWith('{');
        int status = 0;

        if (json) {
            const auto fields = QJsonDocument::fromJson(body.toUtf8()).object();
            if (fields.value("service").toString() != "nginx") return false;
            status = fields.value("status").toInt();
        } else {
            status = combinedStatus(body);
        }

        if (status < 100 || status > 599) return false;

        out.time = line.left(space);
        out.message = (json ? QStringLiteral("Nginx: HTTP %1")
                            : QStringLiteral("HTTP %1 (combined)")).arg(status);
        out.level = "INFO";
        if (status == 404 && missing.reached(id, out.time)) {
            out.level = "LOW";
            out.message += " — серия ответов 404";
        } else if ((status == 401 || status == 403) && denied.reached(id, out.time)) {
            out.level = "LOW";
            out.message += " — серия ответов 401/403";
        } else if (status == 429) {
            out.level = "LOW";
            out.message += " — отклонено по лимиту запросов";
        } else if (status >= 500 && failures.reached(id, out.time)) {
            out.level = "MEDIUM";
            out.message += " — серия серверных ошибок 5xx";
        }
        return true;
    }

private:
    static bool parseError(const QString &time, const QString &body, ParsedLog &out) {
        static const QRegularExpression header(
            "^[0-9]{4}/[0-9]{2}/[0-9]{2} [0-9]{2}:[0-9]{2}:[0-9]{2} "
            "\\[(?:emerg|alert|crit|error|warn|notice|info)\\] "
            "[0-9]+#[0-9]+: (?:\\*[0-9]+ )?");
        const auto match = header.match(body);
        if (!match.hasMatch()) return false;
        const QString message = body.mid(match.capturedEnd());

        struct Rule {
            QRegularExpression pattern;
            QString summary;
            QString level;
        };
        static const Rule rules[] = {
            {QRegularExpression("^access forbidden by rule(?= while |,|$)")
             , "Доступ запрещён правилом Nginx", "LOW"},
            {QRegularExpression("^client intended to send too large body: [0-9]+ bytes(?= while |,|$)")
             , "Размер тела запроса превысил лимит", "LOW"},
            {QRegularExpression("^limiting requests, excess: [0-9]+\\.[0-9]{3} by zone \"")
             , "Применён лимит частоты запросов", "LOW"},
            {QRegularExpression("^limiting connections by zone \"")
             ,"Применён лимит одновременных соединений", "LOW"},
            {QRegularExpression("^upstream timed out \\([0-9]+:")
             , "Истекло время ожидания связи с upstream", "MEDIUM"},
            {QRegularExpression("^upstream prematurely closed connection(?= while |,|$)")
             , "Upstream преждевременно закрыл соединение", "MEDIUM"},
            {QRegularExpression("^no live upstreams(?= while |,|$)")
             , "Нет доступного сервера в группе upstream", "MEDIUM"}
        };

        for (const auto &rule : rules) {
            if (rule.pattern.match(message).hasMatch()) {
                out = {time, QStringLiteral("Nginx: ") + rule.summary, rule.level};
                return true;
            }
        }
        return false;
    }

    static int combinedStatus(const QString &body) {
        // В combined код ответа стоит сразу после запроса в кавычках.
        static const QRegularExpression format(QStringLiteral(
            "^\\S+ - [^\"\\r\\n]*? \\[[0-9]{2}/[A-Za-z]{3}/[0-9]{4}"
            ":[0-9]{2}:[0-9]{2}:[0-9]{2} [+-][0-9]{4}\\] "
            "\"[^\"\\r\\n]*\" ([1-5][0-9]{2}) [0-9]+ "
            "\"[^\"\\r\\n]*\" \"[^\"\\r\\n]*\""
            "(?: \"[^\"\\r\\n]*\")?\\z"));

        return format.match(body).captured(1).toInt();
    }

    EventWindow missing{3};
    EventWindow denied{5};
    EventWindow failures{3};
};

#include "NginxPlugin.moc"
