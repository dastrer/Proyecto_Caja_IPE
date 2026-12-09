#include "app.hpp"
#include <cctype>
#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace {

std::string escape_json(const std::string& s) {
    std::ostringstream out;
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out << "\\\""; break;
            case '\\': out << "\\\\"; break;
            case '\b': out << "\\b";  break;
            case '\f': out << "\\f";  break;
            case '\n': out << "\\n";  break;
            case '\r': out << "\\r";  break;
            case '\t': out << "\\t";  break;
            default:
                if (c < 0x20) {
                    out << "\\u00";
                    const char* hex = "0123456789abcdef";
                    out << hex[(c >> 4) & 0x0f] << hex[c & 0x0f];
                } else {
                    out << static_cast<char>(c);
                }
        }
    }
    return out.str();
}

std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

bool extract_json_string(const std::string& body, const std::string& key, std::string& out_val) {
    std::string pattern = "\"" + key + "\"";
    size_t kpos = body.find(pattern);
    if (kpos == std::string::npos) return false;
    size_t colon = body.find(':', kpos + pattern.size());
    if (colon == std::string::npos) return false;
    size_t q1 = body.find('"', colon + 1);
    if (q1 == std::string::npos) return false;

    out_val.clear();
    for (size_t i = q1 + 1; i < body.size(); ++i) {
        char c = body[i];
        if (c == '\\' && i + 1 < body.size()) {
            char next = body[++i];
            switch (next) {
                case '"':  out_val.push_back('"');  break;
                case '\\': out_val.push_back('\\'); break;
                case 'n':  out_val.push_back('\n'); break;
                case 'r':  out_val.push_back('\r'); break;
                case 't':  out_val.push_back('\t'); break;
                default:   out_val.push_back(next); break;
            }
        } else if (c == '"') {
            return true;
        } else {
            out_val.push_back(c);
        }
    }
    return false;
}

bool extract_json_int64(const std::string& body, const std::string& key, long long& out_val) {
    std::string pattern = "\"" + key + "\"";
    size_t kpos = body.find(pattern);
    if (kpos == std::string::npos) return false;
    size_t colon = body.find(':', kpos + pattern.size());
    if (colon == std::string::npos) return false;

    size_t pos = colon + 1;
    while (pos < body.size() && std::isspace(static_cast<unsigned char>(body[pos]))) ++pos;
    if (pos >= body.size()) return false;

    size_t end = pos;
    if (body[end] == '-') ++end;
    while (end < body.size() && std::isdigit(static_cast<unsigned char>(body[end]))) ++end;
    if (end == pos || (end == pos + 1 && body[pos] == '-')) return false;

    try {
        out_val = std::stoll(body.substr(pos, end - pos));
        return true;
    } catch (...) {
        return false;
    }
}

// Parseo de array de cortes: "cortes":[{"valor":20000,"cantidad":2},...]
std::vector<ArqueoDenominacion> parse_cortes_json(const std::string& body) {
    std::vector<ArqueoDenominacion> lista;
    size_t pos = body.find("\"cortes\"");
    if (pos == std::string::npos) return lista;
    size_t arr_start = body.find('[', pos);
    size_t arr_end = body.find(']', arr_start);
    if (arr_start == std::string::npos || arr_end == std::string::npos) return lista;

    size_t cur = arr_start;
    while (cur < arr_end) {
        size_t obj_start = body.find('{', cur);
        if (obj_start == std::string::npos || obj_start >= arr_end) break;
        size_t obj_end = body.find('}', obj_start);
        if (obj_end == std::string::npos || obj_end > arr_end) break;

        std::string obj = body.substr(obj_start, obj_end - obj_start + 1);
        long long valor = 0, cant = 0;
        if (extract_json_int64(obj, "valor", valor) && extract_json_int64(obj, "cantidad", cant)) {
            ArqueoDenominacion a;
            a.valor_corte_centavos = valor;
            a.cantidad = static_cast<int>(cant);
            a.subtotal_centavos = valor * cant;
            lista.push_back(a);
        }
        cur = obj_end + 1;
    }
    return lista;
}

std::string sesion_to_json(const SesionCaja& s) {
    std::ostringstream o;
    o << "{\"id\":" << s.id
      << ",\"usuario\":\"" << escape_json(s.usuario) << "\""
      << ",\"rol\":\"" << escape_json(s.rol) << "\""
      << ",\"fecha_apertura\":\"" << escape_json(s.fecha_apertura) << "\""
      << ",\"fecha_cierre\":\"" << escape_json(s.fecha_cierre) << "\""
      << ",\"monto_inicial_centavos\":" << s.monto_inicial_centavos
      << ",\"estado\":\"" << escape_json(s.estado) << "\"}";
    return o.str();
}

std::string mov_to_json(const MovimientoCaja& m) {
    std::ostringstream o;
    o << "{\"id\":" << m.id
      << ",\"id_sesion\":" << m.id_sesion
      << ",\"tipo\":\"" << escape_json(m.tipo) << "\""
      << ",\"categoria\":\"" << escape_json(m.categoria) << "\""
      << ",\"comprobante\":\"" << escape_json(m.comprobante) << "\""
      << ",\"monto_centavos\":" << m.monto_centavos
      << ",\"concepto\":\"" << escape_json(m.concepto) << "\""
      << ",\"usuario\":\"" << escape_json(m.usuario) << "\""
      << ",\"fecha_hora\":\"" << escape_json(m.fecha_hora) << "\""
      << ",\"estado\":\"" << escape_json(m.estado) << "\""
      << ",\"motivo_anulacion\":\"" << escape_json(m.motivo_anulacion) << "\""
      << ",\"anulado_por\":\"" << escape_json(m.anulado_por) << "\"}";
    return o.str();
}

std::string resumen_to_json(const ResumenCorte& r, bool incluir_arqueo) {
    std::ostringstream o;
    o << "{\"sesion\":" << sesion_to_json(r.sesion)
      << ",\"total_ingresos_centavos\":" << r.total_ingresos_centavos
      << ",\"total_egresos_centavos\":" << r.total_egresos_centavos
      << ",\"total_gastos_centavos\":" << r.total_gastos_centavos
      << ",\"saldo_esperado_centavos\":" << r.saldo_esperado_centavos;

    if (incluir_arqueo) {
        o << ",\"monto_real_centavos\":" << r.monto_real_centavos
          << ",\"diferencia_centavos\":" << r.diferencia_centavos
          << ",\"dictamen\":\"" << escape_json(r.dictamen) << "\""
          << ",\"denominaciones\":[";
        for (size_t i = 0; i < r.denominaciones.size(); ++i) {
            if (i > 0) o << ",";
            const auto& d = r.denominaciones[i];
            o << "{\"valor_corte_centavos\":" << d.valor_corte_centavos
              << ",\"cantidad\":" << d.cantidad
              << ",\"subtotal_centavos\":" << d.subtotal_centavos << "}";
        }
        o << "]";
    }

    o << ",\"movimientos_activos\":[";
    for (size_t i = 0; i < r.movimientos_activos.size(); ++i) {
        if (i > 0) o << ",";
        o << mov_to_json(r.movimientos_activos[i]);
    }
    o << "],\"movimientos_anulados\":[";
    for (size_t i = 0; i < r.movimientos_anulados.size(); ++i) {
        if (i > 0) o << ",";
        o << mov_to_json(r.movimientos_anulados[i]);
    }
    o << "]}";
    return o.str();
}

std::string read_file(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return "";
    std::ostringstream ss;
    ss << file.rdbuf();
    return ss.str();
}

std::string timestamp_archivo() {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm_val{};
    localtime_s(&tm_val, &t);
    std::ostringstream oss;
    oss << std::put_time(&tm_val, "%Y%m%d_%H%M%S");
    return oss.str();
}

} // namespace

App::App(Database& db, const std::string& public_dir, const std::string& backup_dir)
    : db_(db), public_dir_(public_dir), backup_dir_(backup_dir) {}

void App::setup_routes(httplib::Server& server) {
    server.Get("/", [this](const httplib::Request&, httplib::Response& res) {
        std::string html = read_file(public_dir_ + "/index.html");
        if (html.empty()) {
            res.status = 404;
            res.set_content("No se encontro public/index.html", "text/plain; charset=utf-8");
            return;
        }
        res.set_content(html, "text/html; charset=utf-8");
    });

    server.Get("/app.js", [this](const httplib::Request&, httplib::Response& res) {
        std::string js = read_file(public_dir_ + "/app.js");
        if (js.empty()) {
            res.status = 404;
            res.set_content("", "application/javascript; charset=utf-8");
            return;
        }
        res.set_content(js, "application/javascript; charset=utf-8");
    });

    // Estado global actual (sesión activa + movimientos + saldo + historial de Corte Z)
    server.Get("/api/estado", [this](const httplib::Request&, httplib::Response& res) {
        SesionCaja activa;
        bool found = false;
        if (!db_.get_sesion_activa(activa, found)) {
            res.status = 500;
            res.set_content("{\"error\":\"" + escape_json(db_.last_error()) + "\"}", "application/json; charset=utf-8");
            return;
        }

        std::vector<SesionCaja> cerradas;
        db_.list_sesiones_cerradas(cerradas);

        std::ostringstream o;
        o << "{\"tiene_sesion\":" << (found ? "true" : "false");
        if (found) {
            ResumenCorte parcial;
            db_.calcular_resumen_corte(activa.id, false, parcial);
            std::vector<MovimientoCaja> movs;
            db_.listar_movimientos(activa.id, movs);

            o << ",\"sesion\":" << sesion_to_json(activa)
              << ",\"totales\":{"
              << "\"fondo_inicial_centavos\":" << activa.monto_inicial_centavos
              << ",\"ingresos_centavos\":" << parcial.total_ingresos_centavos
              << ",\"egresos_centavos\":" << parcial.total_egresos_centavos
              << ",\"gastos_centavos\":" << parcial.total_gastos_centavos
              << ",\"saldo_esperado_centavos\":" << parcial.saldo_esperado_centavos
              << "},\"movimientos\":[";
            for (size_t i = 0; i < movs.size(); ++i) {
                if (i > 0) o << ",";
                o << mov_to_json(movs[i]);
            }
            o << "]";
        }

        o << ",\"historial_cierres\":[";
        for (size_t i = 0; i < cerradas.size(); ++i) {
            if (i > 0) o << ",";
            o << sesion_to_json(cerradas[i]);
        }
        o << "]}";
        res.set_content(o.str(), "application/json; charset=utf-8");
    });

    // Etapa 1: Apertura de caja (APERTURA -> ABIERTA)
    server.Post("/api/sesion/abrir", [this](const httplib::Request& req, httplib::Response& res) {
        std::string usuario_raw, rol_raw;
        long long fondo_centavos = -1;

        if (!extract_json_string(req.body, "usuario", usuario_raw) ||
            !extract_json_int64(req.body, "monto_inicial_centavos", fondo_centavos)) {
            res.status = 400;
            res.set_content("{\"error\":\"Faltan datos obligatorios de apertura\"}", "application/json; charset=utf-8");
            return;
        }
        extract_json_string(req.body, "rol", rol_raw);

        std::string usuario = trim(usuario_raw);
        std::string rol = (trim(rol_raw) == "SUPERVISOR") ? "SUPERVISOR" : "CAJERO";

        if (usuario.empty() || fondo_centavos < 1000) {
            res.status = 400;
            res.set_content("{\"error\":\"El fondo inicial minimo para abrir caja es de 10.00 Bs\"}", "application/json; charset=utf-8");
            return;
        }

        SesionCaja creada;
        if (!db_.abrir_sesion(usuario, rol, fondo_centavos, creada)) {
            res.status = 400;
            res.set_content("{\"error\":\"" + escape_json(db_.last_error()) + "\"}", "application/json; charset=utf-8");
            return;
        }

        res.status = 201;
        res.set_content(sesion_to_json(creada), "application/json; charset=utf-8");
    });

    // Etapa 2: Registrar Ingreso, Egreso o Gasto (solo en estado ABIERTA)
    server.Post("/api/movimientos", [this](const httplib::Request& req, httplib::Response& res) {
        SesionCaja activa;
        bool found = false;
        if (!db_.get_sesion_activa(activa, found) || !found) {
            res.status = 400;
            res.set_content("{\"error\":\"No hay una sesion de caja abierta\"}", "application/json; charset=utf-8");
            return;
        }

        std::string tipo, categoria, comprobante, concepto, usuario, rol_operador;
        long long monto_centavos = 0;

        if (!extract_json_string(req.body, "tipo", tipo) ||
            !extract_json_string(req.body, "categoria", categoria) ||
            !extract_json_string(req.body, "concepto", concepto) ||
            !extract_json_int64(req.body, "monto_centavos", monto_centavos)) {
            res.status = 400;
            res.set_content("{\"error\":\"Faltan campos obligatorios (tipo, categoria, concepto, monto)\"}", "application/json; charset=utf-8");
            return;
        }
        extract_json_string(req.body, "comprobante", comprobante);
        extract_json_string(req.body, "usuario", usuario);
        extract_json_string(req.body, "rol_operador", rol_operador);

        tipo = trim(tipo);
        categoria = trim(categoria);
        comprobante = trim(comprobante);
        concepto = trim(concepto);
        usuario = trim(usuario).empty() ? activa.usuario : trim(usuario);

        if (tipo != "INGRESO" && tipo != "EGRESO" && tipo != "GASTO") {
            res.status = 400;
            res.set_content("{\"error\":\"Naturaleza invalida (use INGRESO, EGRESO o GASTO)\"}", "application/json; charset=utf-8");
            return;
        }
        if (concepto.empty() || concepto.size() > 120) {
            res.status = 400;
            res.set_content("{\"error\":\"El concepto es obligatorio y no debe superar 120 caracteres\"}", "application/json; charset=utf-8");
            return;
        }
        if (categoria.empty()) {
            res.status = 400;
            res.set_content("{\"error\":\"La categoria es obligatoria\"}", "application/json; charset=utf-8");
            return;
        }
        if (tipo == "GASTO" && comprobante.empty()) {
            res.status = 400;
            res.set_content("{\"error\":\"Los gastos exigen numero de comprobante o recibo de respaldo\"}", "application/json; charset=utf-8");
            return;
        }
        // Control de rol: retiros de seguridad / entregas centrales exigen SUPERVISOR
        if (tipo == "EGRESO" && (categoria == "Retiro de seguridad / sangria" || categoria == "Entrega a administracion central") &&
            trim(rol_operador) != "SUPERVISOR") {
            res.status = 403;
            res.set_content("{\"error\":\"Permiso denegado: retiros de seguridad requieren rol SUPERVISOR\"}", "application/json; charset=utf-8");
            return;
        }

        MovimientoCaja creado;
        if (!db_.registrar_movimiento(activa.id, tipo, categoria, comprobante, monto_centavos, concepto, usuario, creado)) {
            res.status = 400;
            res.set_content("{\"error\":\"" + escape_json(db_.last_error()) + "\"}", "application/json; charset=utf-8");
            return;
        }

        res.status = 201;
        res.set_content(mov_to_json(creado), "application/json; charset=utf-8");
    });

    // Anulación lógica (prohibido DELETE físico; requiere rol SUPERVISOR)
    server.Post(R"(/api/movimientos/(\d+)/anular)", [this](const httplib::Request& req, httplib::Response& res) {
        int id_mov = 0;
        try {
            id_mov = std::stoi(req.matches[1]);
        } catch (...) {
            res.status = 400;
            res.set_content("{\"error\":\"ID de movimiento invalido\"}", "application/json; charset=utf-8");
            return;
        }

        std::string supervisor, rol, motivo;
        extract_json_string(req.body, "supervisor", supervisor);
        extract_json_string(req.body, "rol", rol);
        extract_json_string(req.body, "motivo", motivo);

        if (trim(rol) != "SUPERVISOR") {
            res.status = 403;
            res.set_content("{\"error\":\"Solo un SUPERVISOR puede anular movimientos\"}", "application/json; charset=utf-8");
            return;
        }
        if (trim(supervisor).empty() || trim(motivo).empty()) {
            res.status = 400;
            res.set_content("{\"error\":\"Debe indicar nombre del supervisor y motivo de anulacion\"}", "application/json; charset=utf-8");
            return;
        }

        if (!db_.anular_movimiento(id_mov, trim(supervisor), trim(motivo))) {
            res.status = 400;
            res.set_content("{\"error\":\"" + escape_json(db_.last_error()) + "\"}", "application/json; charset=utf-8");
            return;
        }

        res.set_content("{\"anulado\":true}", "application/json; charset=utf-8");
    });

    // Reporte Corte X (consulta parcial sin cerrar la sesión)
    server.Get("/api/corte-x", [this](const httplib::Request&, httplib::Response& res) {
        SesionCaja activa;
        bool found = false;
        if (!db_.get_sesion_activa(activa, found) || !found) {
            res.status = 400;
            res.set_content("{\"error\":\"No existe sesion activa para Corte X\"}", "application/json; charset=utf-8");
            return;
        }
        if (activa.estado != "ABIERTA") {
            res.status = 400;
            res.set_content("{\"error\":\"El Corte X solo se emite mientras la caja esta ABIERTA\"}", "application/json; charset=utf-8");
            return;
        }

        ResumenCorte corte_x;
        if (!db_.calcular_resumen_corte(activa.id, false, corte_x)) {
            res.status = 500;
            res.set_content("{\"error\":\"" + escape_json(db_.last_error()) + "\"}", "application/json; charset=utf-8");
            return;
        }
        res.set_content(resumen_to_json(corte_x, false), "application/json; charset=utf-8");
    });

    // Etapa 3: Pasar a estado EN_ARQUEO (bloquea movimientos para arqueo ciego)
    server.Post("/api/sesion/iniciar-arqueo", [this](const httplib::Request&, httplib::Response& res) {
        SesionCaja activa;
        bool found = false;
        if (!db_.get_sesion_activa(activa, found) || !found || activa.estado != "ABIERTA") {
            res.status = 400;
            res.set_content("{\"error\":\"La caja debe estar ABIERTA para iniciar el arqueo\"}", "application/json; charset=utf-8");
            return;
        }
        if (!db_.cambiar_estado_sesion(activa.id, "EN_ARQUEO")) {
            res.status = 500;
            res.set_content("{\"error\":\"" + escape_json(db_.last_error()) + "\"}", "application/json; charset=utf-8");
            return;
        }
        res.set_content("{\"estado\":\"EN_ARQUEO\"}", "application/json; charset=utf-8");
    });

    // Etapa 4: Confirmar conteo físico, cerrar sesión (CERRADA), generar Corte Z y backup
    server.Post("/api/sesion/cerrar", [this](const httplib::Request& req, httplib::Response& res) {
        SesionCaja activa;
        bool found = false;
        if (!db_.get_sesion_activa(activa, found) || !found || activa.estado != "EN_ARQUEO") {
            res.status = 400;
            res.set_content("{\"error\":\"La sesion debe estar en EN_ARQUEO para ejecutar el cierre\"}", "application/json; charset=utf-8");
            return;
        }

        auto cortes = parse_cortes_json(req.body);
        if (cortes.empty()) {
            res.status = 400;
            res.set_content("{\"error\":\"Debe enviar la matriz de conteo por denominacion\"}", "application/json; charset=utf-8");
            return;
        }

        ResumenCorte corte_z;
        if (!db_.guardar_arqueo_y_cerrar(activa.id, cortes, corte_z)) {
            res.status = 400;
            res.set_content("{\"error\":\"" + escape_json(db_.last_error()) + "\"}", "application/json; charset=utf-8");
            return;
        }

        // Respaldo automático tras Corte Z
        std::string bkp_file = backup_dir_ + "/caja_corteZ_S" + std::to_string(activa.id) + "_" + timestamp_archivo() + ".sqlite";
        db_.crear_respaldo(bkp_file);

        res.set_content(resumen_to_json(corte_z, true), "application/json; charset=utf-8");
    });

    // Consulta histórica inmutable de un Corte Z cerrado
    server.Get(R"(/api/corte-z/(\d+))", [this](const httplib::Request& req, httplib::Response& res) {
        int id_sesion = 0;
        try {
            id_sesion = std::stoi(req.matches[1]);
        } catch (...) {
            res.status = 400;
            res.set_content("{\"error\":\"ID de sesion invalido\"}", "application/json; charset=utf-8");
            return;
        }

        ResumenCorte corte_z;
        if (!db_.calcular_resumen_corte(id_sesion, true, corte_z) || corte_z.sesion.estado != "CERRADA") {
            res.status = 404;
            res.set_content("{\"error\":\"Corte Z no encontrado o sesion aun no cerrada\"}", "application/json; charset=utf-8");
            return;
        }
        res.set_content(resumen_to_json(corte_z, true), "application/json; charset=utf-8");
    });
}