#include "nginxaccesslog.h"
#include <QJsonDocument>
#include <QJsonObject>

bool parseNginxLine(const QString &line, QString &time, int &status) {
    const auto space = line.indexOf(' ');//Docker ставит время перед сообщением и отделяет его пробелом.
    if (space <= 0) {
        return false;
    }

    const auto document = QJsonDocument::fromJson(line.mid(space + 1).toUtf8());
    if (!document.isObject()) {
        return false;
    }

    const QJsonObject fields = document.object();
    if (fields.value("service").toString() != "nginx") {
        return false;
    }

    const int code = fields.value("status").toInt();
    if (code < 100 || code > 599) {
        return false;
    }

    time = line.left(space);
    status = code;
    return true;
}

NginxAccessRule::NginxAccessRule() {
    timer.start();
}

bool NginxAccessRule::isRepeated404(const QString &container, int status) {
    if (status != 404) {
        return false;
    }

    const qint64 now = timer.elapsed();
    auto &times = recent404[container];

    // Убираем ответы, полученные минуту назад или раньше.
    while (!times.isEmpty() && now - times.head() >= 60000) {
        times.dequeue();
    }

    times.enqueue(now);
    if (times.size() < 3) {
        return false;
    }
    times.dequeue();
    return true;
}
