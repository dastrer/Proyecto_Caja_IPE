#include "app.hpp"
#include "db.hpp"
#include "httplib.h"
#include <filesystem>
#include <iostream>

int main() {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories("data", ec);
    fs::create_directories("backups", ec);

    Database db("data/caja.db");
    if (!db.is_open()) {
        std::cerr << "Error abriendo SQLite: " << db.last_error() << "\n";
        return 1;
    }

    if (!db.init_schema()) {
        std::cerr << "Error creando tablas: " << db.last_error() << "\n";
        return 1;
    }

    App app(db, "public", "backups");
    httplib::Server server;
    app.setup_routes(server);

    server.set_error_handler([](const httplib::Request&, httplib::Response& res) {
        if (res.body.empty()) {
            res.set_content("{\"error\":\"Error HTTP " + std::to_string(res.status) + "\"}",
                            "application/json; charset=utf-8");
        }
    });

    const char* host = "127.0.0.1";
    const int port = 8080;

    std::cout << "====================================================\n";
    std::cout << " Sistema de Control y Arqueo de Caja (Corte X / Z)\n";
    std::cout << " Servidor activo en: http://" << host << ":" << port << "\n";
    std::cout << " Base de datos: data/caja.db | Backups: backups/\n";
    std::cout << "====================================================\n";

    if (!server.listen(host, port)) {
        std::cerr << "Error al iniciar el servidor en el puerto " << port << "\n";
        return 1;
    }
    return 0;
}