#pragma once

#include <QHttpServer>
#include <QJsonObject>
#include <QString>
#include <QByteArray>
#include "../DB/database.cpp"
#include "../services/AuthService.cpp"
#include "utils.cpp"

inline void registerAuthRoutes(QHttpServer &server, Database &db, AuthService &auth) {
    server.route("/auth/register",
                 QHttpServerRequest::Method::Post,
                 [&](const QHttpServerRequest &req) {
                     QJsonObject body;
                     QString parseErr;
                     QString err;

                     if (!tryParseJsonBody(req, body, parseErr))
                         return errorResponse(400, parseErr);

                     QString nik = body.value("nik").toString().trimmed();
                     QString pass = body.value("passwd").toString();

                     if (nik.isEmpty() || pass.isEmpty())
                         return errorResponse(422,
                                              "nik and passwd required");

                     if (db.userFindByNik(nik))
                         return errorResponse(409,
                                              "User already exists");

                     QByteArray hashed = auth.hashPassword(pass);

                     auto newId = db.userCreate(nik, hashed, &err);
                     if (!newId)
                         return errorResponse(500, err);

                     QString token = auth.generateToken(newId);

                     return jsonResponse(
                         QJsonObject{
                             {"token", token}
                         },
                         QHttpServerResponse::StatusCode::Created
                     );
                 });

    server.route("/auth/login",
                 QHttpServerRequest::Method::Post,
                 [&](const QHttpServerRequest &req) {
                     QJsonObject body;
                     QString parseErr;
                     int minutesLeft = 0;

                     if (!tryParseJsonBody(req, body, parseErr))
                         return errorResponse(400, parseErr);

                     const QString nik = body.value("nik").toString().trimmed();
                     const QString pass = body.value("passwd").toString();

                     if (nik.isEmpty() || pass.isEmpty())
                         return errorResponse(422, "nik and passwd required");

                     QString dbErr;
                     auto userOpt = db.userFindByNik(nik, &dbErr);
                     if (!userOpt)
                         return errorResponse(401, "Invalid credentials");

                     const DbUser user = *userOpt;

                     const QByteArray inputHash = auth.hashPassword(pass);
                     if (user.passwd != inputHash)
                         return errorResponse(401, "Invalid credentials");

                     if (!db.userMinutesToActivation(user.id, minutesLeft, &dbErr))
                         return errorResponse(500, dbErr);

                     const QString token = auth.generateToken(user.id);

                     return jsonResponse(
                         QJsonObject{
                             {"token", token},
                             {"nik", user.nik},
                             {"value", user.value},
                             {"minutesLeft", minutesLeft},
                             {"coefficient", user.coefficient}
                         },
                         QHttpServerResponse::StatusCode::Ok
                     );
                 });
}
