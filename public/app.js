function cajaApp() {
  const CLAVE_SUPERVISOR = "1234";
  const MINIMO_APERTURA_CENTAVOS = 1000; // 10.00 Bs

  const CATALOGO_CATEGORIAS = {
    INGRESO: [
      "Venta al contado",
      "Cobro a clientes",
      "Aporte de efectivo",
      "Reposición de cambio"
    ],
    EGRESO: [
      "Pago a proveedor",
      "Devolución a cliente",
      "Retiro de seguridad / sangría",
      "Entrega a administración central"
    ],
    GASTO: [
      "Limpieza y aseo",
      "Útiles y escritorio",
      "Pasajes / mensajería",
      "Refrigerios y varios"
    ]
  };

  return {
    estado: { tiene_sesion: false, movimientos: [], historial_cierres: [] },

    // Control de perfil y contraseña de supervisor
    perfilActual: "CAJERO",
    rolActivo: "CAJERO",
    supervisorAutenticado: false,
    mostrarLoginSupervisor: false,
    claveSupervisorInput: "",
    errorClaveSupervisor: "",
    accionPendienteSupervisor: null,
    mostrarSoloAnulados: false,

    operadorNombre: "",
    cargando: false,
    mensajeError: "",
    mensajeOk: "",
    reporteActivo: null,

    formApertura: {
      usuario: "",
      montoBs: "10.00"
    },

    formMov: {
      tipo: "INGRESO",
      categoria: CATALOGO_CATEGORIAS.INGRESO[0],
      montoBs: "",
      concepto: "",
      comprobante: ""
    },
    categoriasDisponibles: CATALOGO_CATEGORIAS.INGRESO,

    matrizArqueo: [
      { valor: 20000, tipo: "Billete", cantidad: 0 },
      { valor: 10000, tipo: "Billete", cantidad: 0 },
      { valor: 5000,  tipo: "Billete", cantidad: 0 },
      { valor: 2000,  tipo: "Billete", cantidad: 0 },
      { valor: 1000,  tipo: "Billete", cantidad: 0 },
      { valor: 500,   tipo: "Moneda",  cantidad: 0 },
      { valor: 200,   tipo: "Moneda",  cantidad: 0 },
      { valor: 100,   tipo: "Moneda",  cantidad: 0 },
      { valor: 50,    tipo: "Moneda",  cantidad: 0 },
      { valor: 20,    tipo: "Moneda",  cantidad: 0 },
      { valor: 10,    tipo: "Moneda",  cantidad: 0 }
    ],

    async init() {
      await this.cargarEstado();
    },

    esSupervisor() {
      return this.perfilActual === "SUPERVISOR" && this.supervisorAutenticado;
    },

    sincronizarRol() {
      this.rolActivo = this.esSupervisor() ? "SUPERVISOR" : "CAJERO";
      if (!this.esSupervisor()) {
        this.mostrarSoloAnulados = false;
      }
    },

    solicitarCambioPerfil(nuevoPerfil, callbackTrasLogin = null) {
      this.mensajeError = "";
      if (nuevoPerfil === "CAJERO") {
        this.perfilActual = "CAJERO";
        this.sincronizarRol();
        this.mostrarLoginSupervisor = false;
        this.errorClaveSupervisor = "";
        this.accionPendienteSupervisor = null;
        return;
      }

      if (this.supervisorAutenticado) {
        this.perfilActual = "SUPERVISOR";
        this.sincronizarRol();
        if (typeof callbackTrasLogin === "function") callbackTrasLogin();
        return;
      }

      this.perfilActual = "CAJERO";
      this.sincronizarRol();
      this.claveSupervisorInput = "";
      this.errorClaveSupervisor = "";
      this.accionPendienteSupervisor = callbackTrasLogin;
      this.mostrarLoginSupervisor = true;
    },

    validarClaveSupervisor() {
      if (this.claveSupervisorInput === CLAVE_SUPERVISOR) {
        this.supervisorAutenticado = true;
        this.perfilActual = "SUPERVISOR";
        this.sincronizarRol();
        this.mostrarLoginSupervisor = false;
        this.claveSupervisorInput = "";
        this.errorClaveSupervisor = "";
        this.mensajeOk = "Modo Supervisor activado.";

        const cb = this.accionPendienteSupervisor;
        this.accionPendienteSupervisor = null;
        if (typeof cb === "function") {
          cb();
        }
      } else {
        this.errorClaveSupervisor = "Clave incorrecta. Intenta de nuevo.";
      }
    },

    cancelarLoginSupervisor() {
      this.mostrarLoginSupervisor = false;
      this.claveSupervisorInput = "";
      this.errorClaveSupervisor = "";
      this.accionPendienteSupervisor = null;
      this.perfilActual = "CAJERO";
      this.sincronizarRol();
    },

    salirModoSupervisor() {
      this.supervisorAutenticado = false;
      this.perfilActual = "CAJERO";
      this.sincronizarRol();
      this.mostrarLoginSupervisor = false;
      this.mensajeOk = "Volviste al modo Cajero.";
    },

    etiquetaTipo(tipo) {
      if (tipo === "INGRESO") return "Entrada (+)";
      if (tipo === "EGRESO") return "Salida (-)";
      if (tipo === "GASTO") return "Gasto (-)";
      return tipo;
    },

    etiquetaDictamen(dictamen) {
      if (dictamen === "CUADRADA") return "Caja cuadrada (sin diferencia)";
      if (dictamen === "SOBRANTE") return "Sobra dinero en caja";
      if (dictamen === "FALTANTE") return "Falta dinero en caja";
      return dictamen || "";
    },

    contarMovimientosPorEstado(estadoBuscado) {
      const lista = this.estado.movimientos || [];
      return lista.filter(m => m.estado === estadoBuscado).length;
    },

    movimientosFiltrados() {
      const lista = this.estado.movimientos || [];
      if (this.esSupervisor() && this.mostrarSoloAnulados) {
        return lista.filter(m => m.estado === "ANULADO");
      }
      return lista;
    },

    async parseRespuesta(res) {
      const texto = await res.text();
      let data = {};
      if (texto && texto.trim().length > 0) {
        try {
          data = JSON.parse(texto);
        } catch {
          throw new Error(`Respuesta no válida del servidor (HTTP ${res.status}): ${texto.slice(0, 120)}`);
        }
      }
      if (!res.ok) {
        throw new Error(data.error || `Error del servidor (HTTP ${res.status})`);
      }
      return data;
    },

    aCentavos(valorDecimal) {
      const num = Number(valorDecimal);
      if (!Number.isFinite(num)) return -1;
      return Math.round(num * 100);
    },

    formatearBs(centavos) {
      const val = (Number(centavos) || 0) / 100;
      return val.toLocaleString("es-BO", { minimumFractionDigits: 2, maximumFractionDigits: 2 }) + " Bs";
    },

    actualizarCategorias() {
      this.categoriasDisponibles = CATALOGO_CATEGORIAS[this.formMov.tipo] || [];
      this.formMov.categoria = this.categoriasDisponibles[0] || "";
    },

    async cargarEstado() {
      this.mensajeError = "";
      try {
        const res = await fetch("/api/estado");
        const data = await this.parseRespuesta(res);
        this.estado = data;
        if (data.tiene_sesion && !this.operadorNombre) {
          this.operadorNombre = data.sesion.usuario;
        }
      } catch (err) {
        this.mensajeError = err.message || "Error de conexión con el servidor";
      }
    },

    async abrirTurno() {
      this.mensajeError = "";
      this.mensajeOk = "";
      const centavos = this.aCentavos(this.formApertura.montoBs);

      if (centavos < MINIMO_APERTURA_CENTAVOS) {
        this.mensajeError = "No puedes abrir caja con menos de 10.00 Bs.";
        return;
      }

      this.cargando = true;
      try {
        const res = await fetch("/api/sesion/abrir", {
          method: "POST",
          headers: { "Content-Type": "application/json" },
          body: JSON.stringify({
            usuario: this.formApertura.usuario,
            rol: this.rolActivo,
            monto_inicial_centavos: centavos
          })
        });
        await this.parseRespuesta(res);
        this.operadorNombre = this.formApertura.usuario;
        this.reporteActivo = null;
        this.mensajeOk = "Caja abierta correctamente.";
        await this.cargarEstado();
      } catch (err) {
        this.mensajeError = err.message || "No se pudo abrir la caja";
      } finally {
        this.cargando = false;
      }
    },

    async registrarMovimiento() {
      this.mensajeError = "";
      this.mensajeOk = "";
      const centavos = this.aCentavos(this.formMov.montoBs);
      if (centavos <= 0) {
        this.mensajeError = "El monto debe ser mayor a 0.00 Bs.";
        return;
      }

      const esRetiroEspecial =
        this.formMov.tipo === "EGRESO" &&
        (this.formMov.categoria === "Retiro de seguridad / sangría" ||
         this.formMov.categoria === "Entrega a administración central");

      if (esRetiroEspecial && !this.esSupervisor()) {
        this.solicitarCambioPerfil("SUPERVISOR", () => this.registrarMovimiento());
        return;
      }

      this.cargando = true;
      try {
        const res = await fetch("/api/movimientos", {
          method: "POST",
          headers: { "Content-Type": "application/json" },
          body: JSON.stringify({
            tipo: this.formMov.tipo,
            categoria: this.formMov.categoria,
            comprobante: this.formMov.comprobante,
            concepto: this.formMov.concepto,
            monto_centavos: centavos,
            usuario: this.operadorNombre,
            rol_operador: this.rolActivo
          })
        });
        await this.parseRespuesta(res);
        this.formMov.montoBs = "";
        this.formMov.concepto = "";
        this.formMov.comprobante = "";
        this.mensajeOk = "Movimiento guardado.";
        await this.cargarEstado();
      } catch (err) {
        this.mensajeError = err.message || "Error al guardar el movimiento";
      } finally {
        this.cargando = false;
      }
    },

    async anularMovimiento(idMov) {
      if (!this.esSupervisor()) {
        this.solicitarCambioPerfil("SUPERVISOR", () => this.anularMovimiento(idMov));
        return;
      }

      const motivo = window.prompt("Escribe el motivo obligatorio de anulación:");
      if (!motivo || !motivo.trim()) return;

      this.mensajeError = "";
      this.mensajeOk = "";
      try {
        const res = await fetch(`/api/movimientos/${idMov}/anular`, {
          method: "POST",
          headers: { "Content-Type": "application/json" },
          body: JSON.stringify({
            supervisor: this.operadorNombre || "Supervisor",
            rol: "SUPERVISOR",
            motivo: motivo.trim()
          })
        });
        await this.parseRespuesta(res);
        this.mensajeOk = `Movimiento #${idMov} marcado como anulado.`;
        await this.cargarEstado();
      } catch (err) {
        this.mensajeError = err.message || "No se pudo anular el movimiento";
      }
    },

    async verCorteX() {
      this.mensajeError = "";
      try {
        const res = await fetch("/api/corte-x");
        const data = await this.parseRespuesta(res);
        this.reporteActivo = { esZ: false, data };
      } catch (err) {
        this.mensajeError = err.message || "Error al consultar la revisión parcial";
      }
    },

    async iniciarArqueoCiego() {
      if (!window.confirm("¿Iniciar el conteo para cerrar la caja? Se bloquearán nuevos movimientos hasta terminar.")) {
        return;
      }
      this.mensajeError = "";
      try {
        const res = await fetch("/api/sesion/iniciar-arqueo", { method: "POST" });
        await this.parseRespuesta(res);
        this.reporteActivo = null;
        this.matrizArqueo.forEach(c => c.cantidad = 0);
        await this.cargarEstado();
      } catch (err) {
        this.mensajeError = err.message || "No se pudo iniciar el conteo";
      }
    },

    totalArqueoFisicoCentavos() {
      return this.matrizArqueo.reduce(
        (acc, c) => acc + c.valor * (Math.max(0, Math.floor(Number(c.cantidad) || 0))),
        0
      );
    },

    async confirmarCierreZ() {
      if (!window.confirm("¿Confirmar el conteo y cerrar la caja de forma definitiva?")) {
        return;
      }
      this.cargando = true;
      this.mensajeError = "";
      try {
        const cortes = this.matrizArqueo.map(c => ({
          valor: c.valor,
          cantidad: Math.max(0, Math.floor(Number(c.cantidad) || 0))
        }));
        const res = await fetch("/api/sesion/cerrar", {
          method: "POST",
          headers: { "Content-Type": "application/json" },
          body: JSON.stringify({ cortes })
        });
        const data = await this.parseRespuesta(res);
        this.reporteActivo = { esZ: true, data };
        this.mensajeOk = "Caja cerrada y respaldo generado en backups/.";
        await this.cargarEstado();
      } catch (err) {
        this.mensajeError = err.message || "Error al cerrar la caja";
      } finally {
        this.cargando = false;
      }
    },

    async verCorteZHistorico(idSesion) {
      this.mensajeError = "";
      try {
        const res = await fetch(`/api/corte-z/${idSesion}`);
        const data = await this.parseRespuesta(res);
        this.reporteActivo = { esZ: true, data };
      } catch (err) {
        this.mensajeError = err.message || "Error al cargar el cierre histórico";
      }
    }
  };
}