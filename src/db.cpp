#include "db.hpp"

Database::Database(const std::string& db_path) {
    if (sqlite3_open(db_path.c_str(), &db_) != SQLITE_OK) {
        last_error_ = db_ ? sqlite3_errmsg(db_) : "Error de memoria al abrir SQLite";
        if (db_) {
            sqlite3_close(db_);
            db_ = nullptr;
        }
        return;
    }
    sqlite3_exec(db_, "PRAGMA foreign_keys = ON;", nullptr, nullptr, nullptr);
    sqlite3_exec(db_, "PRAGMA journal_mode = WAL;", nullptr, nullptr, nullptr);
    sqlite3_exec(db_, "PRAGMA synchronous = FULL;", nullptr, nullptr, nullptr);
}

Database::~Database() {
    if (db_) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
}

bool Database::begin_tx() {
    char* err = nullptr;
    if (sqlite3_exec(db_, "BEGIN IMMEDIATE TRANSACTION;", nullptr, nullptr, &err) != SQLITE_OK) {
        last_error_ = err ? err : "Error iniciando transaccion";
        sqlite3_free(err);
        return false;
    }
    return true;
}

bool Database::commit_tx() {
    char* err = nullptr;
    if (sqlite3_exec(db_, "COMMIT;", nullptr, nullptr, &err) != SQLITE_OK) {
        last_error_ = err ? err : "Error confirmando transaccion";
        sqlite3_free(err);
        return false;
    }
    return true;
}

bool Database::rollback_tx() {
    sqlite3_exec(db_, "ROLLBACK;", nullptr, nullptr, nullptr);
    return false;
}

bool Database::init_schema() {
    if (!db_) return false;

    const char* sql =
        "CREATE TABLE IF NOT EXISTS sesiones_caja ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  usuario TEXT NOT NULL,"
        "  rol TEXT NOT NULL DEFAULT 'CAJERO',"
        "  fecha_apertura TEXT NOT NULL DEFAULT (datetime('now', 'localtime')),"
        "  fecha_cierre TEXT,"
        "  monto_inicial_centavos INTEGER NOT NULL CHECK (monto_inicial_centavos >= 0),"
        "  estado TEXT NOT NULL CHECK (estado IN ('ABIERTA', 'EN_ARQUEO', 'CERRADA'))"
        ");"
        "CREATE TABLE IF NOT EXISTS movimientos_caja ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  id_sesion INTEGER NOT NULL,"
        "  tipo TEXT NOT NULL CHECK (tipo IN ('INGRESO', 'EGRESO', 'GASTO')),"
        "  categoria TEXT NOT NULL,"
        "  comprobante TEXT NOT NULL DEFAULT '',"
        "  monto_centavos INTEGER NOT NULL CHECK (monto_centavos > 0),"
        "  concepto TEXT NOT NULL,"
        "  usuario TEXT NOT NULL,"
        "  fecha_hora TEXT NOT NULL DEFAULT (datetime('now', 'localtime')),"
        "  estado TEXT NOT NULL DEFAULT 'ACTIVO' CHECK (estado IN ('ACTIVO', 'ANULADO')),"
        "  motivo_anulacion TEXT NOT NULL DEFAULT '',"
        "  anulado_por TEXT NOT NULL DEFAULT '',"
        "  FOREIGN KEY (id_sesion) REFERENCES sesiones_caja(id) ON DELETE RESTRICT"
        ");"
        "CREATE TABLE IF NOT EXISTS arqueo_denominaciones ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  id_sesion INTEGER NOT NULL,"
        "  valor_corte_centavos INTEGER NOT NULL CHECK (valor_corte_centavos > 0),"
        "  cantidad INTEGER NOT NULL CHECK (cantidad >= 0),"
        "  subtotal_centavos INTEGER NOT NULL CHECK (subtotal_centavos >= 0),"
        "  FOREIGN KEY (id_sesion) REFERENCES sesiones_caja(id) ON DELETE RESTRICT"
        ");";

    char* err = nullptr;
    if (sqlite3_exec(db_, sql, nullptr, nullptr, &err) != SQLITE_OK) {
        last_error_ = err ? err : "Error creando esquema SQLite";
        sqlite3_free(err);
        return false;
    }
    return true;
}

bool Database::get_sesion_activa(SesionCaja& out_sesion, bool& found) {
    found = false;
    const char* sql =
        "SELECT id, usuario, rol, fecha_apertura, COALESCE(fecha_cierre, ''), "
        "       monto_inicial_centavos, estado "
        "FROM sesiones_caja "
        "WHERE estado IN ('ABIERTA', 'EN_ARQUEO') "
        "ORDER BY id DESC LIMIT 1;";

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        last_error_ = sqlite3_errmsg(db_);
        return false;
    }

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        found = true;
        out_sesion.id = sqlite3_column_int(stmt, 0);
        out_sesion.usuario = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
        out_sesion.rol = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
        out_sesion.fecha_apertura = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
        out_sesion.fecha_cierre = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4));
        out_sesion.monto_inicial_centavos = sqlite3_column_int64(stmt, 5);
        out_sesion.estado = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 6));
    }
    sqlite3_finalize(stmt);
    return true;
}

bool Database::get_sesion_by_id(int id_sesion, SesionCaja& out_sesion, bool& found) {
    found = false;
    const char* sql =
        "SELECT id, usuario, rol, fecha_apertura, COALESCE(fecha_cierre, ''), "
        "       monto_inicial_centavos, estado "
        "FROM sesiones_caja WHERE id = ?1;";

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        last_error_ = sqlite3_errmsg(db_);
        return false;
    }
    sqlite3_bind_int(stmt, 1, id_sesion);

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        found = true;
        out_sesion.id = sqlite3_column_int(stmt, 0);
        out_sesion.usuario = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
        out_sesion.rol = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
        out_sesion.fecha_apertura = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
        out_sesion.fecha_cierre = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4));
        out_sesion.monto_inicial_centavos = sqlite3_column_int64(stmt, 5);
        out_sesion.estado = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 6));
    }
    sqlite3_finalize(stmt);
    return true;
}

bool Database::list_sesiones_cerradas(std::vector<SesionCaja>& out_sesiones) {
    out_sesiones.clear();
    const char* sql =
        "SELECT id, usuario, rol, fecha_apertura, COALESCE(fecha_cierre, ''), "
        "       monto_inicial_centavos, estado "
        "FROM sesiones_caja WHERE estado = 'CERRADA' ORDER BY id DESC LIMIT 30;";

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        last_error_ = sqlite3_errmsg(db_);
        return false;
    }

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        SesionCaja s;
        s.id = sqlite3_column_int(stmt, 0);
        s.usuario = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
        s.rol = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
        s.fecha_apertura = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
        s.fecha_cierre = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4));
        s.monto_inicial_centavos = sqlite3_column_int64(stmt, 5);
        s.estado = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 6));
        out_sesiones.push_back(s);
    }
    sqlite3_finalize(stmt);
    return true;
}

bool Database::abrir_sesion(const std::string& usuario, const std::string& rol,
                            long long fondo_inicial_centavos, SesionCaja& out_sesion) {
    if (!begin_tx()) return false;

    // Evitar dos sesiones abiertas simultáneamente
    bool ya_abierta = false;
    SesionCaja existente;
    if (!get_sesion_activa(existente, ya_abierta)) {
        return rollback_tx();
    }
    if (ya_abierta) {
        last_error_ = "Ya existe una sesion de caja activa (ID #" + std::to_string(existente.id) + ")";
        return rollback_tx();
    }

    const char* sql =
        "INSERT INTO sesiones_caja (usuario, rol, monto_inicial_centavos, estado) "
        "VALUES (?1, ?2, ?3, 'ABIERTA') "
        "RETURNING id, usuario, rol, fecha_apertura, COALESCE(fecha_cierre, ''), monto_inicial_centavos, estado;";

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        last_error_ = sqlite3_errmsg(db_);
        return rollback_tx();
    }

    sqlite3_bind_text(stmt, 1, usuario.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, rol.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 3, fondo_inicial_centavos);

    if (sqlite3_step(stmt) != SQLITE_ROW) {
        last_error_ = sqlite3_errmsg(db_);
        sqlite3_finalize(stmt);
        return rollback_tx();
    }

    out_sesion.id = sqlite3_column_int(stmt, 0);
    out_sesion.usuario = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
    out_sesion.rol = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
    out_sesion.fecha_apertura = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
    out_sesion.fecha_cierre = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4));
    out_sesion.monto_inicial_centavos = sqlite3_column_int64(stmt, 5);
    out_sesion.estado = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 6));

    sqlite3_finalize(stmt);
    return commit_tx();
}

bool Database::cambiar_estado_sesion(int id_sesion, const std::string& nuevo_estado) {
    if (!begin_tx()) return false;

    const char* sql = "UPDATE sesiones_caja SET estado = ?1 WHERE id = ?2;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        last_error_ = sqlite3_errmsg(db_);
        return rollback_tx();
    }
    sqlite3_bind_text(stmt, 1, nuevo_estado.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 2, id_sesion);

    if (sqlite3_step(stmt) != SQLITE_DONE) {
        last_error_ = sqlite3_errmsg(db_);
        sqlite3_finalize(stmt);
        return rollback_tx();
    }
    sqlite3_finalize(stmt);
    return commit_tx();
}

bool Database::calcular_totales_internos(int id_sesion, long long& fi, long long& ing,
                                         long long& egr, long long& gas) {
    fi = ing = egr = gas = 0;

    const char* sql_fi = "SELECT monto_inicial_centavos FROM sesiones_caja WHERE id = ?1;";
    sqlite3_stmt* s1 = nullptr;
    if (sqlite3_prepare_v2(db_, sql_fi, -1, &s1, nullptr) != SQLITE_OK) {
        last_error_ = sqlite3_errmsg(db_);
        return false;
    }
    sqlite3_bind_int(s1, 1, id_sesion);
    if (sqlite3_step(s1) == SQLITE_ROW) {
        fi = sqlite3_column_int64(s1, 0);
    } else {
        sqlite3_finalize(s1);
        last_error_ = "Sesion no encontrada";
        return false;
    }
    sqlite3_finalize(s1);

    // Filtra estrictamente estado = 'ACTIVO' para excluir movimientos anulados
    const char* sql_sum =
        "SELECT tipo, COALESCE(SUM(monto_centavos), 0) "
        "FROM movimientos_caja "
        "WHERE id_sesion = ?1 AND estado = 'ACTIVO' "
        "GROUP BY tipo;";

    sqlite3_stmt* s2 = nullptr;
    if (sqlite3_prepare_v2(db_, sql_sum, -1, &s2, nullptr) != SQLITE_OK) {
        last_error_ = sqlite3_errmsg(db_);
        return false;
    }
    sqlite3_bind_int(s2, 1, id_sesion);

    while (sqlite3_step(s2) == SQLITE_ROW) {
        std::string tipo = reinterpret_cast<const char*>(sqlite3_column_text(s2, 0));
        long long total = sqlite3_column_int64(s2, 1);
        if (tipo == "INGRESO") ing = total;
        else if (tipo == "EGRESO") egr = total;
        else if (tipo == "GASTO") gas = total;
    }
    sqlite3_finalize(s2);
    return true;
}

bool Database::registrar_movimiento(int id_sesion, const std::string& tipo,
                                    const std::string& categoria, const std::string& comprobante,
                                    long long monto_centavos, const std::string& concepto,
                                    const std::string& usuario, MovimientoCaja& out_mov) {
    if (monto_centavos <= 0) {
        last_error_ = "El monto debe ser estrictamente positivo";
        return false;
    }

    if (!begin_tx()) return false;

    SesionCaja sesion;
    bool found = false;
    if (!get_sesion_by_id(id_sesion, sesion, found) || !found) {
        last_error_ = "Sesion de caja inexistente";
        return rollback_tx();
    }
    if (sesion.estado != "ABIERTA") {
        last_error_ = "Operacion bloqueada: la caja esta en estado " + sesion.estado;
        return rollback_tx();
    }

    // Regla de suficiencia de liquidez: montoSalida <= saldoActual
    if (tipo == "EGRESO" || tipo == "GASTO") {
        long long fi = 0, ing = 0, egr = 0, gas = 0;
        if (!calcular_totales_internos(id_sesion, fi, ing, egr, gas)) {
            return rollback_tx();
        }
        long long saldo_actual = fi + ing - egr - gas;
        if (monto_centavos > saldo_actual) {
            last_error_ = "Liquidez insuficiente: el monto excede el saldo actual en caja";
            return rollback_tx();
        }
    }

    const char* sql =
        "INSERT INTO movimientos_caja "
        "  (id_sesion, tipo, categoria, comprobante, monto_centavos, concepto, usuario, estado) "
        "VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, 'ACTIVO') "
        "RETURNING id, id_sesion, tipo, categoria, comprobante, monto_centavos, concepto, usuario, fecha_hora, estado;";

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        last_error_ = sqlite3_errmsg(db_);
        return rollback_tx();
    }

    sqlite3_bind_int(stmt, 1, id_sesion);
    sqlite3_bind_text(stmt, 2, tipo.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, categoria.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, comprobante.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 5, monto_centavos);
    sqlite3_bind_text(stmt, 6, concepto.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 7, usuario.c_str(), -1, SQLITE_TRANSIENT);

    if (sqlite3_step(stmt) != SQLITE_ROW) {
        last_error_ = sqlite3_errmsg(db_);
        sqlite3_finalize(stmt);
        return rollback_tx();
    }

    out_mov.id = sqlite3_column_int(stmt, 0);
    out_mov.id_sesion = sqlite3_column_int(stmt, 1);
    out_mov.tipo = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
    out_mov.categoria = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
    out_mov.comprobante = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4));
    out_mov.monto_centavos = sqlite3_column_int64(stmt, 5);
    out_mov.concepto = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 6));
    out_mov.usuario = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 7));
    out_mov.fecha_hora = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 8));
    out_mov.estado = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 9));

    sqlite3_finalize(stmt);
    return commit_tx();
}

// Prohibido DELETE físico: se marca ANULADO dejando trazabilidad completa
bool Database::anular_movimiento(int id_movimiento, const std::string& supervisor,
                                 const std::string& motivo) {
    if (!begin_tx()) return false;

    const char* check_sql =
        "SELECT m.id_sesion, m.tipo, m.monto_centavos, m.estado, s.estado "
        "FROM movimientos_caja m "
        "JOIN sesiones_caja s ON s.id = m.id_sesion "
        "WHERE m.id = ?1;";

    sqlite3_stmt* s1 = nullptr;
    if (sqlite3_prepare_v2(db_, check_sql, -1, &s1, nullptr) != SQLITE_OK) {
        last_error_ = sqlite3_errmsg(db_);
        return rollback_tx();
    }
    sqlite3_bind_int(s1, 1, id_movimiento);

    if (sqlite3_step(s1) != SQLITE_ROW) {
        sqlite3_finalize(s1);
        last_error_ = "Movimiento no encontrado";
        return rollback_tx();
    }

    int id_sesion = sqlite3_column_int(s1, 0);
    std::string tipo = reinterpret_cast<const char*>(sqlite3_column_text(s1, 1));
    long long monto = sqlite3_column_int64(s1, 2);
    std::string est_mov = reinterpret_cast<const char*>(sqlite3_column_text(s1, 3));
    std::string est_ses = reinterpret_cast<const char*>(sqlite3_column_text(s1, 4));
    sqlite3_finalize(s1);

    if (est_ses != "ABIERTA") {
        last_error_ = "No se puede anular un movimiento cuando la caja esta en estado " + est_ses;
        return rollback_tx();
    }
    if (est_mov == "ANULADO") {
        last_error_ = "El movimiento ya fue anulado previamente";
        return rollback_tx();
    }

    // Si se anula un INGRESO, verificar que no deje el saldo en negativo
    if (tipo == "INGRESO") {
        long long fi = 0, ing = 0, egr = 0, gas = 0;
        if (!calcular_totales_internos(id_sesion, fi, ing, egr, gas)) {
            return rollback_tx();
        }
        long long saldo_tras_anular = fi + (ing - monto) - egr - gas;
        if (saldo_tras_anular < 0) {
            last_error_ = "No se puede anular este ingreso porque el saldo de caja quedaria negativo";
            return rollback_tx();
        }
    }

    const char* upd_sql =
        "UPDATE movimientos_caja "
        "SET estado = 'ANULADO', motivo_anulacion = ?1, anulado_por = ?2 "
        "WHERE id = ?3;";

    sqlite3_stmt* s2 = nullptr;
    if (sqlite3_prepare_v2(db_, upd_sql, -1, &s2, nullptr) != SQLITE_OK) {
        last_error_ = sqlite3_errmsg(db_);
        return rollback_tx();
    }
    sqlite3_bind_text(s2, 1, motivo.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(s2, 2, supervisor.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(s2, 3, id_movimiento);

    if (sqlite3_step(s2) != SQLITE_DONE) {
        last_error_ = sqlite3_errmsg(db_);
        sqlite3_finalize(s2);
        return rollback_tx();
    }
    sqlite3_finalize(s2);
    return commit_tx();
}

bool Database::listar_movimientos(int id_sesion, std::vector<MovimientoCaja>& out_movs) {
    out_movs.clear();
    const char* sql =
        "SELECT id, id_sesion, tipo, categoria, comprobante, monto_centavos, concepto, "
        "       usuario, fecha_hora, estado, motivo_anulacion, anulado_por "
        "FROM movimientos_caja WHERE id_sesion = ?1 ORDER BY id DESC;";

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        last_error_ = sqlite3_errmsg(db_);
        return false;
    }
    sqlite3_bind_int(stmt, 1, id_sesion);

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        MovimientoCaja m;
        m.id = sqlite3_column_int(stmt, 0);
        m.id_sesion = sqlite3_column_int(stmt, 1);
        m.tipo = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
        m.categoria = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
        m.comprobante = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4));
        m.monto_centavos = sqlite3_column_int64(stmt, 5);
        m.concepto = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 6));
        m.usuario = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 7));
        m.fecha_hora = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 8));
        m.estado = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 9));
        m.motivo_anulacion = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 10));
        m.anulado_por = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 11));
        out_movs.push_back(m);
    }
    sqlite3_finalize(stmt);
    return true;
}

bool Database::guardar_arqueo_y_cerrar(int id_sesion,
                                       const std::vector<ArqueoDenominacion>& cortes,
                                       ResumenCorte& out_corte_z) {
    if (!begin_tx()) return false;

    SesionCaja sesion;
    bool found = false;
    if (!get_sesion_by_id(id_sesion, sesion, found) || !found) {
        last_error_ = "Sesion no encontrada";
        return rollback_tx();
    }
    if (sesion.estado != "EN_ARQUEO") {
        last_error_ = "La sesion debe estar en estado EN_ARQUEO para cerrar";
        return rollback_tx();
    }

    const char* ins_sql =
        "INSERT INTO arqueo_denominaciones "
        "  (id_sesion, valor_corte_centavos, cantidad, subtotal_centavos) "
        "VALUES (?1, ?2, ?3, ?4);";

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, ins_sql, -1, &stmt, nullptr) != SQLITE_OK) {
        last_error_ = sqlite3_errmsg(db_);
        return rollback_tx();
    }

    for (const auto& c : cortes) {
        if (c.cantidad < 0 || c.valor_corte_centavos <= 0) {
            sqlite3_finalize(stmt);
            last_error_ = "Denominacion o cantidad invalida en arqueo";
            return rollback_tx();
        }
        long long sub = c.valor_corte_centavos * static_cast<long long>(c.cantidad);
        sqlite3_reset(stmt);
        sqlite3_bind_int(stmt, 1, id_sesion);
        sqlite3_bind_int64(stmt, 2, c.valor_corte_centavos);
        sqlite3_bind_int(stmt, 3, c.cantidad);
        sqlite3_bind_int64(stmt, 4, sub);
        if (sqlite3_step(stmt) != SQLITE_DONE) {
            last_error_ = sqlite3_errmsg(db_);
            sqlite3_finalize(stmt);
            return rollback_tx();
        }
    }
    sqlite3_finalize(stmt);

    const char* close_sql =
        "UPDATE sesiones_caja "
        "SET estado = 'CERRADA', fecha_cierre = datetime('now', 'localtime') "
        "WHERE id = ?1;";

    sqlite3_stmt* s_close = nullptr;
    if (sqlite3_prepare_v2(db_, close_sql, -1, &s_close, nullptr) != SQLITE_OK) {
        last_error_ = sqlite3_errmsg(db_);
        return rollback_tx();
    }
    sqlite3_bind_int(s_close, 1, id_sesion);
    if (sqlite3_step(s_close) != SQLITE_DONE) {
        last_error_ = sqlite3_errmsg(db_);
        sqlite3_finalize(s_close);
        return rollback_tx();
    }
    sqlite3_finalize(s_close);

    if (!commit_tx()) return false;
    return calcular_resumen_corte(id_sesion, true, out_corte_z);
}

bool Database::calcular_resumen_corte(int id_sesion, bool incluir_arqueo, ResumenCorte& out_resumen) {
    out_resumen = ResumenCorte{};
    bool found = false;
    if (!get_sesion_by_id(id_sesion, out_resumen.sesion, found) || !found) {
        last_error_ = "Sesion no encontrada";
        return false;
    }

    long long fi = 0, ing = 0, egr = 0, gas = 0;
    if (!calcular_totales_internos(id_sesion, fi, ing, egr, gas)) {
        return false;
    }

    out_resumen.total_ingresos_centavos = ing;
    out_resumen.total_egresos_centavos = egr;
    out_resumen.total_gastos_centavos = gas;
    // Fórmula obligatoria: SE = FI + I - E - G
    out_resumen.saldo_esperado_centavos = fi + ing - egr - gas;

    std::vector<MovimientoCaja> todos;
    if (!listar_movimientos(id_sesion, todos)) return false;
    for (const auto& m : todos) {
        if (m.estado == "ACTIVO") out_resumen.movimientos_activos.push_back(m);
        else out_resumen.movimientos_anulados.push_back(m);
    }

    if (incluir_arqueo) {
        const char* sql_arq =
            "SELECT id, id_sesion, valor_corte_centavos, cantidad, subtotal_centavos "
            "FROM arqueo_denominaciones WHERE id_sesion = ?1 ORDER BY valor_corte_centavos DESC;";
        sqlite3_stmt* s = nullptr;
        if (sqlite3_prepare_v2(db_, sql_arq, -1, &s, nullptr) != SQLITE_OK) {
            last_error_ = sqlite3_errmsg(db_);
            return false;
        }
        sqlite3_bind_int(s, 1, id_sesion);
        long long mr = 0;
        while (sqlite3_step(s) == SQLITE_ROW) {
            ArqueoDenominacion a;
            a.id = sqlite3_column_int(s, 0);
            a.id_sesion = sqlite3_column_int(s, 1);
            a.valor_corte_centavos = sqlite3_column_int64(s, 2);
            a.cantidad = sqlite3_column_int(s, 3);
            a.subtotal_centavos = sqlite3_column_int64(s, 4);
            mr += a.subtotal_centavos;
            out_resumen.denominaciones.push_back(a);
        }
        sqlite3_finalize(s);

        out_resumen.monto_real_centavos = mr;
        // Fórmula obligatoria: D = MR - SE
        out_resumen.diferencia_centavos = mr - out_resumen.saldo_esperado_centavos;
        if (out_resumen.diferencia_centavos == 0) out_resumen.dictamen = "CUADRADA";
        else if (out_resumen.diferencia_centavos > 0) out_resumen.dictamen = "SOBRANTE";
        else out_resumen.dictamen = "FALTANTE";
    }
    return true;
}

bool Database::crear_respaldo(const std::string& backup_path) {
    sqlite3* backup_db = nullptr;
    if (sqlite3_open(backup_path.c_str(), &backup_db) != SQLITE_OK) {
        if (backup_db) sqlite3_close(backup_db);
        return false;
    }
    sqlite3_backup* pBackup = sqlite3_backup_init(backup_db, "main", db_, "main");
    if (pBackup) {
        sqlite3_backup_step(pBackup, -1);
        sqlite3_backup_finish(pBackup);
    }
    int rc = sqlite3_errcode(backup_db);
    sqlite3_close(backup_db);
    return rc == SQLITE_OK;
}