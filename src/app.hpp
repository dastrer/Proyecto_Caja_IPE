#pragma once

#include "db.hpp"
#include "httplib.h"
#include <string>

class App {
public:
    App(Database& db, const std::string& public_dir, const std::string& backup_dir);
    void setup_routes(httplib::Server& server);

private:
    Database& db_;
    std::string public_dir_;
    std::string backup_dir_;
};