#pragma once

#include "models.hpp"
#include <sqlite3.h>
#include <string>
#include <vector>

class Database {
public:
    explicit Database(const std::string& db_path);
    ~Database();

    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    bool is_open() const { return db_ != nullptr; }
    std::string last_error() const { return last_error_; }

    bool init_schema();

    // Gestión de sesiones y máquina de estados
    bool get_sesion_activa(SesionCaja& out_sesion, bool& found);
    bool get_sesion_by_id(int id_sesion, SesionCaja& out_sesion, bool& found);
    bool list_sesiones_cerradas(std::vector<SesionCaja>& out_sesiones);
    bool abrir_sesion(const std::string& usuario, const std::string& rol,
                      long long fondo_inicial_centavos, SesionCaja& out_sesion);
    bool cambiar_estado_sesion(int id_sesion, const std::string& nuevo_estado);

    // Movimientos (con validación transaccional de liquidez y anulación lógica)
    bool registrar_movimiento(int id_sesion, const std::string& tipo,
                              const std::string& categoria, const std::string& comprobante,
                              long long monto_centavos, const std::string& concepto,
                              const std::string& usuario, MovimientoCaja& out_mov);
    bool anular_movimiento(int id_movimiento, const std::string& supervisor,
                           const std::string& motivo);
    bool listar_movimientos(int id_sesion, std::vector<MovimientoCaja>& out_movs);

    // Arqueo ciego y cierre definitivo (Corte X y Corte Z)
    bool guardar_arqueo_y_cerrar(int id_sesion,
                                 const std::vector<ArqueoDenominacion>& cortes,
                                 ResumenCorte& out_corte_z);
    bool calcular_resumen_corte(int id_sesion, bool incluir_arqueo, ResumenCorte& out_resumen);
    bool crear_respaldo(const std::string& backup_path);

private:
    sqlite3* db_ = nullptr;
    std::string last_error_;

    bool begin_tx();
    bool commit_tx();
    bool rollback_tx();
    bool calcular_totales_internos(int id_sesion, long long& fi, long long& ing,
                                   long long& egr, long long& gas);
};