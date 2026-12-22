#ifndef DBCONFIG_H
#define DBCONFIG_H

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlDatabase>
#include <QSqlError>
#include <QString>

// Database settings read from the server's config.json (new or legacy layout).
struct DbConfig {
    QString host = QStringLiteral("127.0.0.1");
    int port = 3306;
    QString user;
    QString password;
    QString name = QStringLiteral("Sysmonitor");

    static bool load(const QString& path, DbConfig& out, QString& error) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            error = QObject::tr("Cannot open %1").arg(path);
            return false;
        }
        QJsonParseError parseError{};
        const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
        if (parseError.error != QJsonParseError::NoError) {
            error = QObject::tr("Invalid JSON: %1").arg(parseError.errorString());
            return false;
        }

        DbConfig c;
        if (doc.isArray()) {
            const QJsonObject d = doc.array().at(0).toObject();
            const QString addr = d.value("dbAddress").toString();
            c.host = addr.section(':', 0, 0);
            if (addr.contains(':')) c.port = addr.section(':', 1, 1).toInt();
            c.user = d.value("dbUser").toString();
            c.password = d.value("dbPassword").toString();
            c.name = d.value("dbName").toString(c.name);
        } else {
            const QJsonObject d = doc.object().value("database").toObject();
            if (d.isEmpty()) {
                error = QObject::tr("Missing \"database\" section");
                return false;
            }
            c.host = d.value("host").toString(c.host);
            c.port = d.value("port").toInt(c.port);
            c.user = d.value("user").toString();
            c.password = d.value("password").toString();
            c.name = d.value("name").toString(c.name);
        }
        const QByteArray envPw = qgetenv("MONITOR_DB_PASSWORD");
        if (!envPw.isEmpty()) c.password = QString::fromUtf8(envPw);
        if (c.user.isEmpty()) {
            error = QObject::tr("Database user is empty");
            return false;
        }
        out = c;
        return true;
    }
};

#endif // DBCONFIG_H
