#pragma once

#include <string>
#include <vector>

// Todas las cifras monetarias se almacenan estrictamente en centavos (long long)
struct SesionCaja {
    int id = 0;
    std::string usuario;
    std::string rol; // "CAJERO" o "SUPERVISOR"
    std::string fecha_apertura;
    std::string fecha_cierre;
    long long monto_inicial_centavos = 0;
    std::string estado; // "ABIERTA", "EN_ARQUEO", "CERRADA"
};

struct MovimientoCaja {
    int id = 0;
    int id_sesion = 0;
    std::string tipo;      // "INGRESO", "EGRESO", "GASTO"
    std::string categoria; // Ej: "Venta contado", "Proveedor", "Limpieza", etc.
    std::string comprobante;
    long long monto_centavos = 0;
    std::string concepto;
    std::string usuario;
    std::string fecha_hora;
    std::string estado; // "ACTIVO" o "ANULADO"
    std::string motivo_anulacion;
    std::string anulado_por;
};

struct ArqueoDenominacion {
    int id = 0;
    int id_sesion = 0;
    long long valor_corte_centavos = 0; // Ej: 20000 (200 Bs), 50 (0.50 Bs)
    int cantidad = 0;
    long long subtotal_centavos = 0;
};

struct ResumenCorte {
    SesionCaja sesion;
    long long total_ingresos_centavos = 0;
    long long total_egresos_centavos = 0;
    long long total_gastos_centavos = 0;
    long long saldo_esperado_centavos = 0; // FI + I - E - G
    long long monto_real_centavos = 0;     // Suma de arqueo_denominaciones
    long long diferencia_centavos = 0;     // MR - SE
    std::string dictamen;                  // "CUADRADA", "SOBRANTE", "FALTANTE"
    std::vector<MovimientoCaja> movimientos_activos;
    std::vector<MovimientoCaja> movimientos_anulados;
    std::vector<ArqueoDenominacion> denominaciones;
};