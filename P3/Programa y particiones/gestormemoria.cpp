// ============================================================================
// José Miguel Martínez García, 20523176T 
//
// gestormemoria.cpp  -  Práctica 3 de Sistemas Operativos 2026/2027
//  Simulación de gestión de memoria con PARTICIONES DINÁMICAS.
//  Algoritmos de asignación: PEOR HUECO y MEJOR HUECO.
// 
//  Formato del fichero de entrada (una línea por proceso):
//      <Proceso> <Instante_llegada> <Memoria_requerida> <Tiempo_de_ejecución>
//
//  Salidas:
//    - particiones.txt          : una línea por instante en que cambia la memoria
//    - particiones_grafico.txt  : la barra dibujada de cada uno de esos instantes
//    - terminal                 : tras CADA movimiento (carga o liberación) se
//                                 muestra barra, tabla en columnas y resumen
//
//  Organización del código:
//    1. Constantes y estructuras de datos
//    2. Clase GestorMemoria  (la memoria y los algoritmos de asignación)
//    3. Lectura del fichero de procesos
//    4. Clase Simulacion     (el reloj y los eventos de entrada/salida)
//    5. Menú principal
// ============================================================================
#include <algorithm>
#include <climits>
#include <deque>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace std;

// ============================================================================
//  1. CONSTANTES Y ESTRUCTURAS DE DATOS
// ============================================================================
const int MEMORIA_TOTAL = 2000;  // memoria total del sistema
const int UNIDAD        = 100;   // unidad mínima de asignación
const int ANCHO_UNIDAD  = 4;     // caracteres que ocupa cada UNIDAD en la barra

enum class Algoritmo { PEOR_HUECO = 1, MEJOR_HUECO = 2 };

// Una partición: ocupada por un proceso o hueco libre.
// No guardamos un booleano aparte: "proceso vacío" significa "hueco".
struct Particion {
    int    inicio;
    int    tam;
    string proceso;  // "" => hueco
    bool libre() const { return proceso.empty(); }
};

struct Proceso {
    string nombre;
    int llegada  = 0;
    int memoria  = 0;  // memoria pedida tal cual viene en el fichero
    int duracion = 0;
    int tam      = 0;  // memoria pedida redondeada a múltiplo de UNIDAD
    int fin      = -1; // instante de fin; se calcula cuando el proceso se carga
};

// Datos agregados de la memoria libre, para el resumen de fragmentación.
struct Estadisticas {
    int libreTotal = 0;
    int nHuecos    = 0;
    int mayorHueco = 0;
};

// ============================================================================
//  2. GESTOR DE MEMORIA
//  La memoria se modela como un vector de particiones ORDENADO por dirección
//  que siempre cubre los 2000 completos, sin solapes ni agujeros. Gracias a eso
//  "el vecino de la derecha" de una partición es simplemente el índice i+1.
// ============================================================================
class GestorMemoria {
public:
    explicit GestorMemoria(Algoritmo a) : alg(a) {
        mem.push_back({0, MEMORIA_TOTAL, ""});  // al inicio: un único hueco enorme
    }

    // ---- Operaciones sobre la memoria --------------------------------------

    // Intenta cargar un proceso. Devuelve false si ningún hueco es suficiente.
    bool asignar(const string& nombre, int tam) {
        int idx = buscarHueco(tam);
        if (idx < 0) return false;
        ocuparHueco(idx, tam, nombre);
        return true;
    }

    // Libera la partición de un proceso y fusiona huecos contiguos.
    void liberar(const string& nombre) {
        for (auto& p : mem) {
            if (p.proceso == nombre) {
                p.proceso.clear();
                break;  // los nombres son únicos, no hace falta seguir buscando
            }
        }
        // Sin esta fusión la memoria se llenaría de huecos pequeños adyacentes
        // que juntos sí darían para un proceso grande.
        fusionarHuecos();
    }

    // ---- Salida de texto (ficheros) ----------------------------------------

    // Línea para particiones.txt: "t [inicio estado tam] ..."
    string estadoTexto(int t) const {
        ostringstream ss;
        ss << t;
        for (const auto& p : mem)
            ss << " [" << p.inicio << " " << (p.libre() ? "hueco" : p.proceso)
               << " " << p.tam << "]";
        return ss.str();
    }

    // Barra horizontal con las direcciones justo debajo:
    //   |###P1###|##P2##|.......|
    //   0        300    500     2000
    string dibujo() const {
        return " " + barraHorizontal() + "\n " + lineaDirecciones();
    }

    // ---- Salida por terminal -----------------------------------------------

    // Estado completo tras un movimiento: cabecera, barra, tabla y resumen.
    void mostrar(int t, const string& evento) const {
        mostrarCabecera(t, evento);
        cout << dibujo() << "\n\n";
        mostrarTabla();
        mostrarResumen(calcularEstadisticas());
    }

private:
    Algoritmo         alg;
    vector<Particion> mem;

    // ---- Algoritmos de asignación ------------------------------------------

    // Devuelve el índice del hueco elegido según el algoritmo, o -1 si no cabe.
    // Recorremos todos los huecos y nos quedamos con el "mejor candidato" según
    // el criterio. Usamos comparaciones estrictas (> y <), así que ante un
    // empate gana el primer hueco encontrado, es decir, el de dirección más baja.
    int buscarHueco(int tam) const {
        int elegido = -1;
        for (int i = 0; i < (int)mem.size(); i++) {
            if (!cabe(mem[i], tam)) continue;
            if (elegido < 0 || esMejorCandidato(mem[i], mem[elegido])) elegido = i;
        }
        return elegido;
    }

    // ¿Es esta partición un hueco con espacio suficiente?
    static bool cabe(const Particion& p, int tam) {
        return p.libre() && p.tam >= tam;
    }

    // ¿Es 'nuevo' mejor que 'actual' según el algoritmo seleccionado?
    bool esMejorCandidato(const Particion& nuevo, const Particion& actual) const {
        if (alg == Algoritmo::PEOR_HUECO) return nuevo.tam > actual.tam;  // el MÁS GRANDE
        return nuevo.tam < actual.tam;  // MEJOR HUECO: el MÁS PEQUEÑO que todavía quepa
    }

    // ---- Modificación de la lista de particiones ---------------------------

    // Coloca el proceso al principio del hueco 'idx'.
    void ocuparHueco(int idx, int tam, const string& nombre) {
        if (mem[idx].tam == tam) {
            // Encaja justo: basta con "poner nombre" al hueco.
            mem[idx].proceso = nombre;
            return;
        }
        // Hay que partir el hueco en dos: [proceso nuevo][resto del hueco].
        // El proceso se queda con el principio del hueco, y el hueco original
        // "se encoge" desplazando su inicio hacia delante. Insertamos la
        // partición nueva justo delante para mantener el orden por dirección.
        Particion nueva{mem[idx].inicio, tam, nombre};
        mem[idx].inicio += tam;
        mem[idx].tam    -= tam;
        mem.insert(mem.begin() + idx, nueva);
    }

    void fusionarHuecos() {
        // El índice i solo avanza cuando NO se fusiona: tras absorber al vecino,
        // el nuevo vecino de i podría ser otro hueco (p. ej. hueco-hueco-hueco),
        // así que hay que volver a comprobar la misma posición.
        for (size_t i = 0; i + 1 < mem.size();) {
            if (mem[i].libre() && mem[i + 1].libre()) {
                mem[i].tam += mem[i + 1].tam;
                mem.erase(mem.begin() + i + 1);
            } else {
                i++;
            }
        }
    }

    // ---- Dibujo de la barra horizontal -------------------------------------

    // Cada partición ocupa (tam/UNIDAD)*ANCHO_UNIDAD caracteres en total;
    // restamos 1 porque el último es la raya '|' que la separa de la
    // siguiente. Así el ancho de cada trozo es proporcional a su tamaño.
    static int anchoBarra(const Particion& p) {
        return p.tam / UNIDAD * ANCHO_UNIDAD - 1;
    }

    // Contenido de una partición dentro de la barra: puntos si es hueco, o el
    // nombre centrado entre '#' si es un proceso.
    static string rellenoBarra(const Particion& p) {
        int ancho = anchoBarra(p);
        if (p.libre()) return string(ancho, '.');

        // Si el nombre es más largo que el espacio disponible se recorta.
        string n = p.proceso.substr(0, ancho);
        int pad  = ancho - (int)n.size();
        int izq  = pad / 2;
        return string(izq, '#') + n + string(pad - izq, '#');
    }

    string barraHorizontal() const {
        string barra = "|";
        for (const auto& p : mem) barra += rellenoBarra(p) + "|";
        return barra;
    }

    // La dirección se escribe con el mismo ancho que su partición
    // (ancho + 1 = contenido + raya), de modo que cada número queda
    // justo debajo de la raya donde empieza esa partición.
    string lineaDirecciones() const {
        string dirs;
        for (const auto& p : mem) {
            string d = to_string(p.inicio);
            d.resize(anchoBarra(p) + 1, ' ');
            dirs += d;
        }
        return dirs + to_string(MEMORIA_TOTAL);  // dirección final, bajo la última raya
    }

    // ---- Dibujo de la tabla en columnas ------------------------------------

    void mostrarCabecera(int t, const string& evento) const {
        cout << "\n+--------------------------------------------------------------+\n"
             << "| t = " << t << "  ->  " << evento << "\n"
             << "+--------------------------------------------------------------+\n";
    }

    void mostrarTabla() const {
        cout << "  Inicio |   Fin | Tamaño | Estado  | Mapa (1 car. = " << UNIDAD << ")\n";
        mostrarSeparadorTabla();
        for (const auto& p : mem) mostrarFila(p);
        mostrarSeparadorTabla();
    }

    static void mostrarSeparadorTabla() {
        cout << "  -------+-------+--------+---------+----------------------\n";
    }

    // 'left'/'right' solo afectan al setw de la columna de estado: los
    // nombres van pegados a la izquierda y los números a la derecha.
    static void mostrarFila(const Particion& p) {
        cout << "  " << setw(6) << p.inicio << " | " << setw(5) << p.inicio + p.tam - 1
             << " | " << setw(6) << p.tam << " | " << left << setw(7)
             << (p.libre() ? "hueco" : p.proceso) << right << " | "
             << string(p.tam / UNIDAD, p.libre() ? '.' : '#') << "\n";
    }

    // ---- Resumen de fragmentación ------------------------------------------

    Estadisticas calcularEstadisticas() const {
        Estadisticas e;
        for (const auto& p : mem) {
            if (!p.libre()) continue;
            e.libreTotal += p.tam;
            e.nHuecos++;
            e.mayorHueco = max(e.mayorHueco, p.tam);
        }
        return e;
    }

    // Fragmentación externa: hay memoria libre suficiente en total, pero
    // repartida en varios huecos, de modo que quizá no sirve para un
    // proceso grande. Comparar "libre total" con "mayor hueco" lo deja ver.
    static void mostrarResumen(const Estadisticas& e) {
        cout << "  Libre total: " << e.libreTotal << "  |  Nº de huecos: " << e.nHuecos
             << "  |  Mayor hueco: " << e.mayorHueco << "\n";
    }
};

// ============================================================================
//  3. LECTURA DEL FICHERO DE PROCESOS
// ============================================================================

// Redondeo hacia ARRIBA al múltiplo de UNIDAD con aritmética entera:
// sumar (UNIDAD-1) antes de dividir hace que cualquier resto cuente como
// una unidad más. Ej.: 250 -> (250+99)/100 = 3 -> 300.
int redondearAUnidad(int memoria) {
    return (memoria + UNIDAD - 1) / UNIDAD * UNIDAD;
}

// Los nombres deben ser únicos porque GestorMemoria::liberar busca por nombre.
bool nombreRepetido(const vector<Proceso>& procs, const string& nombre) {
    return any_of(procs.begin(), procs.end(),
                  [&](const Proceso& q) { return q.nombre == nombre; });
}

bool datosValidos(const Proceso& p) {
    return p.llegada >= 0 && p.memoria > 0 && p.duracion > 0;
}

// Interpreta una línea del fichero. Devuelve true si contiene un proceso
// utilizable (y lo deja en 'p'). Las líneas vacías o comentarios se saltan en
// silencio; las incorrectas se saltan con un aviso por pantalla.
bool procesarLinea(const string& linea, int nLinea, const vector<Proceso>& previos,
                   Proceso& p) {
    istringstream ss(linea);

    // Si la línea está vacía, la primera extracción falla; si empieza por '#'
    // se trata como comentario.
    if (!(ss >> p.nombre) || p.nombre[0] == '#') return false;

    if (!(ss >> p.llegada >> p.memoria >> p.duracion) || !datosValidos(p)) {
        cerr << "Aviso: línea " << nLinea << " incorrecta, se ignora.\n";
        return false;
    }

    p.tam = redondearAUnidad(p.memoria);
    if (p.tam > MEMORIA_TOTAL) {
        cerr << "Aviso: " << p.nombre << " pide más memoria (" << p.memoria
             << ") que la total del sistema, se ignora.\n";
        return false;
    }
    if (nombreRepetido(previos, p.nombre)) {
        cerr << "Aviso: nombre de proceso repetido (" << p.nombre << "), se ignora.\n";
        return false;
    }
    return true;
}

bool leerProcesos(const string& fichero, vector<Proceso>& procs) {
    ifstream f(fichero);
    if (!f) {
        cerr << "Error: no se puede abrir '" << fichero << "'\n";
        return false;
    }
    string linea;
    int nLinea = 0;
    while (getline(f, linea)) {
        nLinea++;
        Proceso p;
        if (procesarLinea(linea, nLinea, procs, p)) procs.push_back(p);
    }
    return true;
}

// ============================================================================
//  4. SIMULACIÓN
//  No avanzamos el reloj de uno en uno: saltamos directamente al siguiente
//  instante en el que ocurre algo (llegada o fin de proceso).
//  En cada instante con eventos, el orden es:
//    1) terminan los procesos que acaban (se libera su memoria)
//    2) llegan los procesos nuevos (pasan a la cola de espera)
//    3) se cargan procesos de la cola de espera en orden FIFO mientras quepan
//  Liberar ANTES de cargar es importante: un proceso que llega justo cuando
//  otro termina puede aprovechar el hueco que acaba de quedar.
// ============================================================================
class Simulacion {
public:
    Simulacion(Algoritmo a, vector<Proceso> p, const string& ficheroSalida)
        : alg(a), procs(move(p)), gm(a), out(ficheroSalida),
          grafico("particiones_grafico.txt") {
        // stable_sort mantiene el orden del fichero entre procesos que llegan
        // en el mismo instante, así el resultado es predecible.
        stable_sort(procs.begin(), procs.end(),
                    [](const Proceso& x, const Proceso& y) { return x.llegada < y.llegada; });
        nombreSalida = ficheroSalida;
    }

    void ejecutar() {
        mostrarTitulo();
        while (quedaTrabajo()) {
            int t = proximoInstante();
            // Protección: si hay procesos en espera pero nada en ejecución ni
            // por llegar no habría forma de avanzar. No debería pasar (con la
            // memoria vacía cualquier proceso válido cabe), pero evita un bucle
            // infinito.
            if (t == INT_MAX) break;

            bool huboSalidas = procesarSalidas(t);
            procesarLlegadas(t);
            bool huboCargas = cargarEnEspera(t);

            // A los ficheros solo se escribe UNA línea por instante (al final
            // de procesar todos sus eventos), como pide el enunciado.
            if (huboSalidas || huboCargas) guardarInstante(t);
        }
        mostrarFinal();
    }

private:
    Algoritmo       alg;
    vector<Proceso> procs;
    GestorMemoria   gm;
    ofstream        out;
    ofstream        grafico;
    string          nombreSalida;

    size_t      siguiente = 0;  // índice del siguiente proceso por llegar
    deque<int>  espera;         // índices de procesos esperando memoria (FIFO)
    vector<int> ejecucion;      // índices de procesos que están en memoria

    // ---- Control del reloj -------------------------------------------------

    bool quedaTrabajo() const {
        return siguiente < procs.size() || !espera.empty() || !ejecucion.empty();
    }

    // El próximo instante interesante es el mínimo entre la siguiente llegada y
    // el fin más cercano de los procesos en ejecución. Devuelve INT_MAX si no
    // hay ningún evento pendiente.
    int proximoInstante() const {
        int t = INT_MAX;
        if (siguiente < procs.size()) t = procs[siguiente].llegada;
        for (int i : ejecucion) t = min(t, procs[i].fin);
        return t;
    }

    // ---- Eventos de cada instante ------------------------------------------

    // 1) Libera los procesos que terminan en t. Devuelve true si liberó alguno.
    bool procesarSalidas(int t) {
        bool hubo = false;
        // Idioma típico para borrar mientras se recorre: erase() devuelve el
        // iterador siguiente, y solo hacemos ++it cuando NO borramos.
        for (auto it = ejecucion.begin(); it != ejecucion.end();) {
            if (procs[*it].fin == t) {
                terminarProceso(procs[*it], t);
                it   = ejecucion.erase(it);
                hubo = true;
            } else {
                ++it;
            }
        }
        return hubo;
    }

    // 2) Mete en la cola los procesos que llegan en t. Todavía no ocupan
    //    memoria, solo esperan su turno.
    void procesarLlegadas(int t) {
        while (siguiente < procs.size() && procs[siguiente].llegada == t) {
            cout << "\n[t = " << t << "] Llega " << procs[siguiente].nombre
                 << " y pide " << procs[siguiente].tam << "\n";
            espera.push_back((int)siguiente++);
        }
    }

    // 3) Intenta cargar procesos de la cola. Devuelve true si cargó alguno.
    // FIFO estricto: si el primero de la cola no cabe, paramos aunque alguno
    // de los siguientes (más pequeño) sí cupiera. Así nadie adelanta a nadie y
    // no hay inanición de los procesos grandes.
    bool cargarEnEspera(int t) {
        bool hubo = false;
        while (!espera.empty()) {
            Proceso& p = procs[espera.front()];
            if (!cargarProceso(p, t)) {
                avisarEspera(p, t);
                break;
            }
            ejecucion.push_back(espera.front());
            espera.pop_front();
            hubo = true;
        }
        return hubo;
    }

    // ---- Acciones sobre un proceso concreto --------------------------------

    void terminarProceso(const Proceso& p, int t) {
        gm.liberar(p.nombre);
        gm.mostrar(t, "Termina " + p.nombre + " (libera " + to_string(p.tam) + ")");
    }

    // Intenta meter el proceso en memoria; si lo consigue, fija su instante de
    // fin. El fin se calcula desde el instante real de carga, no desde la
    // llegada: si el proceso tuvo que esperar, empieza a ejecutar más tarde.
    bool cargarProceso(Proceso& p, int t) {
        if (!gm.asignar(p.nombre, p.tam)) return false;
        p.fin = t + p.duracion;
        gm.mostrar(t, "Se carga " + p.nombre + " (" + to_string(p.tam) + ")");
        return true;
    }

    void avisarEspera(const Proceso& p, int t) const {
        cout << "\n[t = " << t << "] " << p.nombre << " (" << p.tam
             << ") espera: no hay ningún hueco suficiente.\n";
    }

    // ---- Salida a ficheros y mensajes generales ----------------------------

    void guardarInstante(int t) {
        out << gm.estadoTexto(t) << "\n";
        grafico << "t = " << t << "\n" << gm.dibujo() << "\n\n";
    }

    void mostrarTitulo() const {
        cout << "\n=============== Simulación con "
             << (alg == Algoritmo::PEOR_HUECO ? "PEOR HUECO" : "MEJOR HUECO")
             << " ===============\n";
    }

    void mostrarFinal() const {
        cout << "\nResultado guardado en '" << nombreSalida
             << "' (dibujo también en 'particiones_grafico.txt').\n";
    }
};

// ============================================================================
//  5. MENÚ PRINCIPAL
// ============================================================================
void mostrarMenu() {
    cout << "\n===== GESTOR DE MEMORIA (particiones dinámicas) =====\n"
         << "1. Peor hueco\n"
         << "2. Mejor hueco\n"
         << "0. Salir\n"
         << "Opción: ";
}

// Lee la opción del menú. Devuelve false si el usuario quiere salir
// (opción 0) o si la entrada no es un número (p. ej. fin de fichero).
bool leerOpcion(int& op) {
    return (cin >> op) && op != 0;
}

// Pide el fichero, lo carga y lanza la simulación con el algoritmo elegido.
void ejecutarOpcion(int op) {
    string fichero;
    cout << "Fichero de procesos: ";
    cin >> fichero;

    vector<Proceso> procs;
    if (!leerProcesos(fichero, procs)) return;
    if (procs.empty()) {
        cout << "No hay procesos válidos en el fichero.\n";
        return;
    }
    // Los valores 1 y 2 del menú coinciden con los del enum, por eso el cast.
    Simulacion sim(static_cast<Algoritmo>(op), procs, "particiones.txt");
    sim.ejecutar();
}

int main() {
    int op;
    while (mostrarMenu(), leerOpcion(op)) {
        if (op != 1 && op != 2) {
            cout << "Opción no válida.\n";
            continue;
        }
        ejecutarOpcion(op);
    }
    cout << "Fin.\n";
    return 0;
}