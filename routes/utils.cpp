#pragma once

#include <QHttpServerResponse>
#include <QHttpServerRequest>
#include <QJsonObject>
#include <QJsonDocument>
#include <QHttpHeaders>

inline QHttpHeaders corsHeaders() {
    QHttpHeaders h;
    h.append(QHttpHeaders::WellKnownHeader::AccessControlAllowOrigin, "*");
    h.append(QHttpHeaders::WellKnownHeader::AccessControlAllowMethods,
             "GET, POST, PUT, PATCH, DELETE, OPTIONS");
    h.append(QHttpHeaders::WellKnownHeader::AccessControlAllowHeaders,
             "Content-Type, Authorization");
    h.append(QHttpHeaders::WellKnownHeader::AccessControlMaxAge, "86400");
    return h;
}

inline QHttpServerResponse jsonResponse(
    const QJsonObject &obj,
    QHttpServerResponse::StatusCode status =
            QHttpServerResponse::StatusCode::Ok) {
    QHttpServerResponse resp(obj, status);
    auto h = corsHeaders();
    h.append(QHttpHeaders::WellKnownHeader::ContentType,
             "application/json; charset=utf-8");
    resp.setHeaders(h);
    return resp;
}

inline QHttpServerResponse errorResponse(int status, const QString &msg) {
    return jsonResponse(
        QJsonObject{
            {"ok", false},
            {"error", msg}
        },
        QHttpServerResponse::StatusCode(status)
    );
}

inline bool tryParseJsonBody(
    const QHttpServerRequest &req,
    QJsonObject &out,
    QString &err) {
    const QByteArray body = req.body();
    if (body.isEmpty()) {
        err = "Empty body";
        return false;
    }

    QJsonParseError pe;
    QJsonDocument doc = QJsonDocument::fromJson(body, &pe);

    if (pe.error != QJsonParseError::NoError) {
        err = pe.errorString();
        return false;
    }

    if (!doc.isObject()) {
        err = "JSON must be object";
        return false;
    }

    out = doc.object();
    return true;
}
