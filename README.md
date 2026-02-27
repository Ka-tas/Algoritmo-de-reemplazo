# Simulador de Reemplazo de Páginas

> **Sistemas Operativos — Gestión de Memoria Virtual**
> Universidad Nacional de San Antonio Abad del Cusco (UNSAAC)

Simulador interactivo de los 8 algoritmos clásicos de reemplazo de páginas,
con salida de consola ASCII y una interfaz web completa en HTML5/JavaScript.

---

## Algoritmos implementados

| Algoritmo | Bits | Descripción |
|---|---|---|
| **FIFO** | — | Reemplaza la página más antigua |
| **Óptimo** | — | Cota inferior teórica (conoce el futuro) |
| **LRU** | — | Least Recently Used |
| **MFU** | — | Most Frequently Used |
| **LFU** | — | Least Frequently Used |
| **Reloj (Clock)** | `[b]` | Variante circular de FIFO con bit de referencia |
| **Segunda Oportunidad** | `[b]` | FIFO con segunda oportunidad si R=1 |
| **NRU** | `(R/M)` | Not Recently Used — 4 clases según bits R y M |

---

## Uso

### Opción A — Interfaz web (sin compilar)

Abre `simulador.html` directamente en cualquier navegador moderno.

- Ingresa la cadena de referencias, número de marcos y tipos de acceso R/W
- Selecciona uno o todos los algoritmos
- Visualiza la evolución paso a paso con bits, reloj y métricas

### Opción B — Simulador de consola (C++)

```bash
# Compilar
g++ -O2 -std=c++17 -o simulator simulator.cpp

# Ejecutar
./simulator        # Linux / macOS
simulator.exe      # Windows
```

**Ejemplo de sesión:**
```
Cadena de referencias: 7 0 1 2 0 3 4 2 3 0 3 2 1 2 0 1 7 0 1
Número de marcos: 3
Tipos de acceso (R/W): [Enter para todo lectura]
Periodo reset bit R (NRU): 4

--- Menu ---
 1. FIFO
 2. Optimo
 3. LRU  ...  8. NRU   9. Todos   0. Salir
```

---

## Características

- **Consola ASCII pura** — sin caracteres Unicode que se corrompan en Windows
- **Bits (R/M)** — NRU muestra `(1/0)` para lectura, `(1/1)` para escritura
- **Fila del Reloj** — indica `▶M[k]` en qué marco apunta la manecilla
- **Reset periódico** — NRU resetea bit R cada N refs (interrupción de temporizador)
- **Tabla comparativa** — fallos, aciertos, tasas y tiempo de ejecución
- **Conceptos de SO** — llamadas al sistema, interrupciones, TLB, tabla de páginas

---

## Estructura del proyecto

```
page-replacement-simulator/
├── simulator.cpp          # Simulador C++17 (backend)
├── simulador.html         # Interfaz web HTML5/JS (standalone)
├── informe.tex            # Informe académico en LaTeX
├── capturas/              # Capturas de pantalla del simulador
│   ├── cap01_formulario.png
│   ├── cap02_fifo.png
│   ├── cap02_LRU.png
│   └── ...
└── README.md
```

---

## Conceptos de SO relacionados

- **Page Fault** → interrupción INT 14 → `do_page_fault()` → `alloc_page()` → `swap_readpage()`
- **Bit R** (Referenced): puesto a 1 por la MMU en cualquier acceso; reseteado por timer interrupt
- **Bit M** (Modified/Dirty): puesto a 1 en escrituras; exige write-back al expulsar
- **TLB**: caché de traducción de direcciones — un acierto evita consultar la tabla de páginas

---

## Requisitos

- **Interfaz web:** cualquier navegador moderno (Chrome, Firefox, Edge)
- **Consola:** compilador C++17 — `g++` (GCC/MinGW en Windows)

---

## Referencia

- Tanenbaum & Bos — *Sistemas Operativos Modernos*, 4.ª ed., Cap. 3
- Silberschatz, Galvin & Gagne — *Fundamentos de SO*, 10.ª ed., Caps. 9-10
