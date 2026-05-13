#include <iostream>
#include <cassert>

#include "services/AuthService.cpp"

void testGeneratesTokenAndValidatesUser() {
    std::cout << "Running testGeneratesTokenAndValidatesUser... ";

    QByteArray secret = "secret_key";
    AuthService authService(secret);
    quint64 expectedUserId = 12345;

    QString token = authService.generateToken(expectedUserId);

    QByteArray authHeaderValue = "Bearer " + token.toUtf8();

    std::optional<quint64> actualUserId = authService.checkAuth(authHeaderValue);

    assert(actualUserId.has_value() && "Error");
    assert(actualUserId.value() == expectedUserId && "Извлечённый токен пользователя не соответствует");

    std::cout << "OK!" << std::endl;
}

void testCheckAuthFailsOnInvalidToken() {
    std::cout << "Running testCheckAuthFailsOnInvalidToken... ";

    AuthService authService("secret");

    QByteArray badHeaderValue = "Bearer invalid_token_123";

    auto actualUserId = authService.checkAuth(badHeaderValue);

    assert(!actualUserId.has_value() && "invalid token");

    std::cout << "OK!" << std::endl;
}

int main() {
    testGeneratesTokenAndValidatesUser();
    testCheckAuthFailsOnInvalidToken();

    return 0;
}