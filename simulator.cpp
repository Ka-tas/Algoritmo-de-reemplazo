// Simulador de Reemplazo de Paginas
// Compile: g++ -O2 -std=c++17 -o simulator simulator.cpp
// Run:     simulator.exe

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
  #include <shellapi.h>
#endif

#include <iostream>
#include <fstream>
#include <vector>
#include <deque>
#include <list>
#include <unordered_map>
#include <algorithm>
#include <iomanip>
#include <string>
#include <chrono>
#include <sstream>
#include <limits>

// ─── Types ──────────────────────────────────────────────────────────────────
using Pages = std::vector<int>;
using FrameState = std::vector<int>;   // -1 = empty frame

struct BitState { int R = 0, M = 0; };

struct Result {
    std::string algo_name;
    int page_faults = 0, hits = 0;
    std::vector<FrameState>            table_history;
    std::vector<bool>                  fault_history;
    std::vector<std::vector<BitState>> bits_history;   // per step, per frame
    std::vector<int>                   hand_history;   // -1 = N/A
    double time_ms   = 0.0;
    bool   has_bits  = false;   // show R/M or ref bit
    bool   has_hand  = false;   // show clock-hand row
    bool   is_nru    = false;   // use (R/M) format vs [b] format
};

// ─── Helpers ────────────────────────────────────────────────────────────────
static inline bool in_frames(const FrameState& f, int page) {
    for (int x : f) if (x == page) return true;
    return false;
}
static inline int empty_slot(const FrameState& f) {
    for (int i = 0; i < (int)f.size(); i++) if (f[i] == -1) return i;
    return -1;
}

// ─── FIFO ───────────────────────────────────────────────────────────────────
Result simulate_fifo(const Pages& refs, int num_frames,
                     const std::vector<bool>&) {
    auto t0 = std::chrono::high_resolution_clock::now();
    Result res; res.algo_name = "FIFO";
    FrameState frames(num_frames, -1);
    std::deque<int> q;

    for (int page : refs) {
        bool hit = in_frames(frames, page);
        if (hit) { res.hits++; res.fault_history.push_back(false); }
        else {
            res.page_faults++; res.fault_history.push_back(true);
            int es = empty_slot(frames);
            if (es != -1) { frames[es] = page; q.push_back(page); }
            else {
                int v = q.front(); q.pop_front();
                for (int& f : frames) if (f == v) { f = page; break; }
                q.push_back(page);
            }
        }
        res.table_history.push_back(frames);
        res.bits_history.emplace_back(num_frames);
        res.hand_history.push_back(-1);
    }
    res.time_ms = std::chrono::duration<double,std::milli>(
        std::chrono::high_resolution_clock::now()-t0).count();
    return res;
}

// ─── OPT ────────────────────────────────────────────────────────────────────
Result simulate_opt(const Pages& refs, int num_frames,
                    const std::vector<bool>&) {
    auto t0 = std::chrono::high_resolution_clock::now();
    Result res; res.algo_name = "Optimo";
    FrameState frames(num_frames, -1);
    std::deque<int> arrival;

    for (int i = 0; i < (int)refs.size(); i++) {
        int page = refs[i];
        bool hit = in_frames(frames, page);
        if (hit) { res.hits++; res.fault_history.push_back(false); }
        else {
            res.page_faults++; res.fault_history.push_back(true);
            int es = empty_slot(frames);
            if (es != -1) { frames[es] = page; arrival.push_back(page); }
            else {
                // Find next use of each frame page
                std::vector<int> nxt(num_frames, std::numeric_limits<int>::max());
                for (int k = 0; k < num_frames; k++)
                    for (int j = i+1; j < (int)refs.size(); j++)
                        if (refs[j] == frames[k]) { nxt[k] = j; break; }
                int mx = *std::max_element(nxt.begin(), nxt.end());
                // FIFO tiebreak
                int vi = -1;
                for (int a : arrival)
                    for (int k = 0; k < num_frames; k++)
                        if (frames[k]==a && nxt[k]==mx && vi==-1) vi=k;
                int vp = frames[vi];
                for (auto it=arrival.begin(); it!=arrival.end(); ++it)
                    if (*it==vp) { arrival.erase(it); break; }
                frames[vi] = page; arrival.push_back(page);
            }
        }
        res.table_history.push_back(frames);
        res.bits_history.emplace_back(num_frames);
        res.hand_history.push_back(-1);
    }
    res.time_ms = std::chrono::duration<double,std::milli>(
        std::chrono::high_resolution_clock::now()-t0).count();
    return res;
}

// ─── LRU ────────────────────────────────────────────────────────────────────
Result simulate_lru(const Pages& refs, int num_frames,
                    const std::vector<bool>&) {
    auto t0 = std::chrono::high_resolution_clock::now();
    Result res; res.algo_name = "LRU";
    std::list<int> lst;
    std::unordered_map<int,std::list<int>::iterator> mp;
    FrameState frames(num_frames, -1);

    for (int page : refs) {
        auto it = mp.find(page);
        if (it != mp.end()) {
            res.hits++; res.fault_history.push_back(false);
            lst.erase(it->second); lst.push_front(page); mp[page]=lst.begin();
        } else {
            res.page_faults++; res.fault_history.push_back(true);
            int es = empty_slot(frames);
            if (es != -1) { frames[es]=page; }
            else {
                int v = lst.back(); lst.pop_back(); mp.erase(v);
                for (int& f : frames) if (f==v) { f=page; break; }
            }
            lst.push_front(page); mp[page]=lst.begin();
        }
        res.table_history.push_back(frames);
        res.bits_history.emplace_back(num_frames);
        res.hand_history.push_back(-1);
    }
    res.time_ms = std::chrono::duration<double,std::milli>(
        std::chrono::high_resolution_clock::now()-t0).count();
    return res;
}

// ─── MFU ────────────────────────────────────────────────────────────────────
Result simulate_mfu(const Pages& refs, int num_frames,
                    const std::vector<bool>&) {
    auto t0 = std::chrono::high_resolution_clock::now();
    Result res; res.algo_name = "MFU";
    FrameState frames(num_frames, -1);
    std::unordered_map<int,int> freq;
    std::deque<int> arrival;

    for (int page : refs) {
        bool hit = in_frames(frames, page);
        freq[page]++;
        if (hit) { res.hits++; res.fault_history.push_back(false); }
        else {
            res.page_faults++; res.fault_history.push_back(true);
            int es = empty_slot(frames);
            if (es != -1) { frames[es]=page; arrival.push_back(page); }
            else {
                int mxf=-1;
                for (int a:arrival) mxf=std::max(mxf,freq[a]);
                int v=-1;
                for (int a:arrival) if(freq[a]==mxf){v=a;break;}
                for (int& f:frames) if(f==v){f=page;break;}
                for (auto it=arrival.begin();it!=arrival.end();++it)
                    if(*it==v){arrival.erase(it);break;}
                freq.erase(v); arrival.push_back(page);
            }
        }
        res.table_history.push_back(frames);
        res.bits_history.emplace_back(num_frames);
        res.hand_history.push_back(-1);
    }
    res.time_ms = std::chrono::duration<double,std::milli>(
        std::chrono::high_resolution_clock::now()-t0).count();
    return res;
}

// ─── LFU ────────────────────────────────────────────────────────────────────
Result simulate_lfu(const Pages& refs, int num_frames,
                    const std::vector<bool>&) {
    auto t0 = std::chrono::high_resolution_clock::now();
    Result res; res.algo_name = "LFU";
    FrameState frames(num_frames, -1);
    std::unordered_map<int,int> freq;
    std::deque<int> arrival;

    for (int page : refs) {
        bool hit = in_frames(frames, page);
        freq[page]++;
        if (hit) { res.hits++; res.fault_history.push_back(false); }
        else {
            res.page_faults++; res.fault_history.push_back(true);
            int es = empty_slot(frames);
            if (es != -1) { frames[es]=page; arrival.push_back(page); }
            else {
                int mnf=std::numeric_limits<int>::max();
                for (int a:arrival) mnf=std::min(mnf,freq[a]);
                int v=-1;
                for (int a:arrival) if(freq[a]==mnf){v=a;break;}
                for (int& f:frames) if(f==v){f=page;break;}
                for (auto it=arrival.begin();it!=arrival.end();++it)
                    if(*it==v){arrival.erase(it);break;}
                freq.erase(v); arrival.push_back(page);
            }
        }
        res.table_history.push_back(frames);
        res.bits_history.emplace_back(num_frames);
        res.hand_history.push_back(-1);
    }
    res.time_ms = std::chrono::duration<double,std::milli>(
        std::chrono::high_resolution_clock::now()-t0).count();
    return res;
}

// ─── Reloj (Clock) ──────────────────────────────────────────────────────────
Result simulate_clock(const Pages& refs, int num_frames,
                      const std::vector<bool>&) {
    auto t0 = std::chrono::high_resolution_clock::now();
    Result res; res.algo_name = "Reloj";
    res.has_bits = true; res.has_hand = true;
    FrameState frames(num_frames, -1);
    std::vector<int> rb(num_frames, 0);
    int hand = 0, filled = 0;

    for (int page : refs) {
        bool hit = false;
        for (int k=0; k<num_frames; k++)
            if (frames[k]==page) { hit=true; rb[k]=1; break; }

        if (hit) { res.hits++; res.fault_history.push_back(false); }
        else {
            res.page_faults++; res.fault_history.push_back(true);
            if (filled < num_frames) {
                frames[hand]=page; rb[hand]=1;
                hand=(hand+1)%num_frames; filled++;
            } else {
                while (rb[hand]==1) { rb[hand]=0; hand=(hand+1)%num_frames; }
                frames[hand]=page; rb[hand]=1;
                hand=(hand+1)%num_frames;
            }
        }
        res.table_history.push_back(frames);
        res.hand_history.push_back(hand);   // next position hand will inspect
        std::vector<BitState> bs(num_frames);
        for (int k=0; k<num_frames; k++) if(frames[k]!=-1) bs[k].R=rb[k];
        res.bits_history.push_back(bs);
    }
    res.time_ms = std::chrono::duration<double,std::milli>(
        std::chrono::high_resolution_clock::now()-t0).count();
    return res;
}

// ─── Segunda Oportunidad ─────────────────────────────────────────────────────
Result simulate_second_chance(const Pages& refs, int num_frames,
                               const std::vector<bool>&) {
    auto t0 = std::chrono::high_resolution_clock::now();
    Result res; res.algo_name = "Segunda Oportunidad";
    res.has_bits = true; res.has_hand = true;
    std::deque<std::pair<int,int>> dq;  // (page, ref_bit)

    for (int page : refs) {
        bool hit = false;
        for (auto& p : dq) if (p.first==page) { hit=true; p.second=1; break; }

        if (hit) { res.hits++; res.fault_history.push_back(false); }
        else {
            res.page_faults++; res.fault_history.push_back(true);
            if ((int)dq.size() < num_frames) {
                dq.push_back({page,1});
            } else {
                while (dq.front().second==1) {
                    auto fr=dq.front(); dq.pop_front();
                    fr.second=0; dq.push_back(fr);
                }
                dq.pop_front(); dq.push_back({page,1});
            }
        }
        FrameState fs(num_frames,-1);
        std::vector<BitState> bs(num_frames);
        for (int k=0; k<(int)dq.size(); k++) {
            fs[k]=dq[k].first; bs[k].R=dq[k].second;
        }
        res.table_history.push_back(fs);
        res.bits_history.push_back(bs);
        res.hand_history.push_back(0);  // front of queue = slot 0
    }
    res.time_ms = std::chrono::duration<double,std::milli>(
        std::chrono::high_resolution_clock::now()-t0).count();
    return res;
}

// ─── NRU ────────────────────────────────────────────────────────────────────
// Classes: 0=(R=0,M=0)  1=(R=0,M=1)  2=(R=1,M=0)  3=(R=1,M=1)
// Read  -> R=1, M unchanged        displayed as (1/0) or (1/1)
// Write -> R=1, M=1                displayed as (1/1)
// Reset R bits every reset_period references
Result simulate_nru(const Pages& refs, int num_frames,
                    const std::vector<bool>& writes,
                    int reset_period = 4) {
    auto t0 = std::chrono::high_resolution_clock::now();
    Result res; res.algo_name = "NRU";
    res.has_bits = true; res.is_nru = true;
    FrameState frames(num_frames, -1);
    std::vector<int> R(num_frames,0), M(num_frames,0);
    std::deque<int> arrival;  // frame slot indices in FIFO order
    int ref_cnt = 0;

    for (int i=0; i<(int)refs.size(); i++) {
        int page = refs[i];
        bool is_write = (i < (int)writes.size()) ? writes[i] : false;

        // Periodic reset of R bits (simulates timer interrupt clearing R bits)
        if (ref_cnt > 0 && ref_cnt % reset_period == 0)
            for (int k=0; k<num_frames; k++) R[k]=0;
        ref_cnt++;

        bool hit = false;
        for (int k=0; k<num_frames; k++) {
            if (frames[k]==page) {
                hit=true; R[k]=1; if(is_write) M[k]=1; break;
            }
        }
        if (hit) { res.hits++; res.fault_history.push_back(false); }
        else {
            res.page_faults++; res.fault_history.push_back(true);
            int es = empty_slot(frames);
            if (es != -1) {
                frames[es]=page; R[es]=1; M[es]=is_write?1:0;
                arrival.push_back(es);
            } else {
                // Evict lowest class, FIFO tiebreak
                int vi = -1;
                for (int cls=0; cls<=3 && vi==-1; cls++) {
                    int tr=(cls>=2)?1:0, tm=(cls==1||cls==3)?1:0;
                    for (int a:arrival)
                        if (R[a]==tr && M[a]==tm) { vi=a; break; }
                }
                // If the evicted page was modified (M=1), conceptually write-back to disk
                // (this is where the OS issues a disk I/O system call)
                frames[vi]=page; R[vi]=1; M[vi]=is_write?1:0;
                for (auto it=arrival.begin(); it!=arrival.end(); ++it)
                    if (*it==vi) { arrival.erase(it); break; }
                arrival.push_back(vi);
            }
        }
        res.table_history.push_back(frames);
        res.hand_history.push_back(-1);
        std::vector<BitState> bs(num_frames);
        for (int k=0; k<num_frames; k++) { bs[k].R=R[k]; bs[k].M=M[k]; }
        res.bits_history.push_back(bs);
    }
    res.time_ms = std::chrono::duration<double,std::milli>(
        std::chrono::high_resolution_clock::now()-t0).count();
    return res;
}

// ─── NRU class helper ───────────────────────────────────────────────────────
static int nru_class(int R, int M) { return R*2 + M; }  // 0,1,2,3

// ════════════════════════════════════════════════════════════════════════════
//  CONSOLE DISPLAY  (ASCII only – no box-drawing characters)
// ════════════════════════════════════════════════════════════════════════════

static std::string cell_str(int page, const BitState& bs,
                             bool has_bits, bool is_nru) {
    if (page == -1) return "-";
    std::string s = std::to_string(page);
    if (!has_bits) return s;
    if (is_nru) return s + "(" + std::to_string(bs.R) + "/" + std::to_string(bs.M) + ")";
    return s + "[" + std::to_string(bs.R) + "]";
}

void print_console(const Result& res, const Pages& refs,
                   const std::vector<bool>& writes) {
    int n = (int)refs.size();
    int nf = res.table_history.empty() ? 0 : (int)res.table_history[0].size();

    // Column width depends on content
    int cw = 4;
    if (res.has_bits && res.is_nru)  cw = 9;   // "99(1/1)" + pad
    else if (res.has_bits)           cw = 6;   // "99[1]" + pad
    const int lw = 10;  // label width

    // ── Header ──
    std::string sep(lw + 1 + n * cw, '=');
    std::string title = " " + res.algo_name +
                        " | Marcos: " + std::to_string(nf) +
                        " | Refs: "   + std::to_string(n);
    std::cout << "\n" << sep << "\n"
              << std::left << std::setw((int)sep.size()) << title << "\n"
              << sep << "\n";

    // ── Ref row ──
    std::cout << std::left << std::setw(lw) << "Ref" << ":";
    for (int i=0; i<n; i++) std::cout << std::right << std::setw(cw) << refs[i];
    std::cout << "\n";

    // ── Access type row (R / W) ──
    std::cout << std::left << std::setw(lw) << "Acceso" << ":";
    for (int i=0; i<n; i++)
        std::cout << std::right << std::setw(cw)
                  << ((i < (int)writes.size() && writes[i]) ? "W" : "R");
    std::cout << "\n" << std::string(lw+1+n*cw, '-') << "\n";

    // ── Frame rows ──
    for (int f=0; f<nf; f++) {
        std::cout << std::left << std::setw(lw) << ("M["+std::to_string(f)+"]") << ":";
        for (int i=0; i<n; i++) {
            int pg = res.table_history[i][f];
            std::string c = cell_str(pg, res.bits_history[i][f], res.has_bits, res.is_nru);
            std::cout << std::right << std::setw(cw) << c;
        }
        std::cout << "\n";
    }

    // ── Hand row (Clock / Segunda Oportunidad) ──
    if (res.has_hand) {
        std::string lbl = (res.algo_name == "Reloj") ? "Mano" : "Frente";
        std::cout << std::left << std::setw(lw) << lbl << ":";
        for (int i=0; i<n; i++) {
            std::string c = (res.hand_history[i] >= 0)
                            ? ">M[" + std::to_string(res.hand_history[i]) + "]"
                            : "-";
            std::cout << std::right << std::setw(cw) << c;
        }
        std::cout << "\n";
    }

    // NRU: show class row
    if (res.is_nru) {
        std::cout << std::left << std::setw(lw) << "Clase" << ":";
        for (int i=0; i<n; i++) {
            if (!res.fault_history[i]) { std::cout << std::right << std::setw(cw) << "H"; continue; }
            // Find which frame changed
            int cls_shown = -1;
            for (int f=0; f<nf; f++) {
                bool chg = (i==0) ? (res.table_history[i][f]!=-1)
                                   : (res.table_history[i][f]!=res.table_history[i-1][f]);
                if (chg) { cls_shown = nru_class(res.bits_history[i][f].R,
                                                  res.bits_history[i][f].M); break; }
            }
            std::cout << std::right << std::setw(cw)
                      << (cls_shown>=0 ? ("C"+std::to_string(cls_shown)) : "?");
        }
        std::cout << "\n";
    }

    std::cout << std::string(lw+1+n*cw, '-') << "\n";

    // ── F/H row ──
    std::cout << std::left << std::setw(lw) << "" << ":";
    for (int i=0; i<n; i++)
        std::cout << std::right << std::setw(cw) << (res.fault_history[i]?"F":"H");
    std::cout << "\n\n";

    // ── Metrics ──
    int tot = res.page_faults + res.hits;
    double fr = tot>0 ? 100.0*res.page_faults/tot : 0.0;
    double hr = tot>0 ? 100.0*res.hits/tot : 0.0;
    std::cout << std::left << std::setw(35)
              << "Fallos de pagina (interrupciones)" << ": " << res.page_faults << "\n";
    std::cout << std::left << std::setw(35)
              << "Aciertos (sin llamada al SO)"      << ": " << res.hits << "\n";
    std::cout << std::left << std::setw(35) << "Tasa de fallos"
              << ": " << std::fixed << std::setprecision(2) << fr << "%\n";
    std::cout << std::left << std::setw(35) << "Tasa de aciertos"
              << ": " << std::fixed << std::setprecision(2) << hr << "%\n";
    std::cout << std::left << std::setw(35) << "Tiempo de ejecucion"
              << ": " << std::fixed << std::setprecision(3) << res.time_ms << " ms\n";
    if (res.is_nru) {
        std::cout << "  Leyenda bits: (R/M)  Clases NRU: C0=(0/0) C1=(0/1) C2=(1/0) C3=(1/1)\n";
        std::cout << "  Lectura  -> R=1, M sin cambio  =>  (1/0)\n";
        std::cout << "  Escritura -> R=1, M=1          =>  (1/1)\n";
    } else if (res.has_bits) {
        std::cout << "  Leyenda bits: [b]  b=bit de referencia (0=no usado, 1=usado)\n";
    }
}

// Needed forward declaration trick: compute nf from result
static int num_frames_from(const Result& r) {
    return r.table_history.empty() ? 0 : (int)r.table_history[0].size();
}

// ════════════════════════════════════════════════════════════════════════════
//  HTML GENERATION
// ════════════════════════════════════════════════════════════════════════════

static std::string html_esc(const std::string& s) {
    std::string out; out.reserve(s.size());
    for (char c : s) {
        if      (c=='<') out+="&lt;";
        else if (c=='>') out+="&gt;";
        else if (c=='&') out+="&amp;";
        else if (c=='"') out+="&quot;";
        else out+=c;
    }
    return out;
}

static std::string algo_desc(const std::string& name) {
    if (name=="FIFO")
        return "Reemplaza la pagina que lleva <b>mas tiempo</b> en memoria (la mas antigua). "
               "Implementado con una cola FIFO. Simple pero puede sufrir la <b>anomalia de Belady</b>.";
    if (name=="Optimo")
        return "Reemplaza la pagina cuyo <b>proximo uso</b> ocurrira mas tarde en el futuro. "
               "Optimo teorico — requiere conocimiento previo de la cadena; sirve como cota inferior de fallos.";
    if (name=="LRU")
        return "Reemplaza la pagina <b>menos recientemente usada</b>. Aproximacion practica del optimo. "
               "Implementado con lista doblemente enlazada + mapa hash para O(1).";
    if (name=="MFU")
        return "Reemplaza la pagina <b>mas frecuentemente usada</b>. Heuristica que asume que paginas "
               "muy referenciadas ya no seran necesarias.";
    if (name=="LFU")
        return "Reemplaza la pagina <b>menos frecuentemente usada</b>. Penaliza paginas raramente accedidas.";
    if (name=="Reloj")
        return "Variante circular de FIFO con <b>bit de referencia</b>. La mano avanza dando segunda "
               "oportunidad (limpia bit R) antes de reemplazar. Aproximacion eficiente de LRU.";
    if (name=="Segunda Oportunidad")
        return "FIFO mejorado: si el bit R=1 al inspeccionar, se limpia a 0 y la pagina se mueve "
               "al final de la cola (<b>segunda oportunidad</b>). Solo reemplaza si R=0.";
    if (name=="NRU")
        return "Clasifica paginas en <b>4 clases</b> segun bits R (referencia) y M (modificacion). "
               "Reemplaza de la clase mas baja. El bit R se resetea periodicamente por interrupcion de temporizador.";
    return "";
}

// Build one algorithm section as HTML string
static std::string result_to_html(const Result& res, const Pages& refs) {
    std::ostringstream o;
    int n   = (int)refs.size();
    int nf  = num_frames_from(res);

    int tot = res.page_faults + res.hits;
    double fr = tot>0 ? 100.0*res.page_faults/tot : 0.0;
    double hr = tot>0 ? 100.0*res.hits/tot : 0.0;

    o << "<section class='algo-section' id='" << html_esc(res.algo_name) << "'>\n";
    o << "<h2 class='algo-title'>" << html_esc(res.algo_name) << "</h2>\n";
    o << "<p class='algo-desc'>" << algo_desc(res.algo_name) << "</p>\n";

    // Legend
    if (res.has_bits) {
        o << "<div class='legend'>";
        if (res.is_nru) {
            o << "<span class='leg-item'><b>(R/M)</b>: bits por marco &mdash; "
                 "Lectura&rarr;(1/0) &nbsp; Escritura&rarr;(1/1) &nbsp; "
                 "Reset R cada N refs &nbsp; "
                 "Clases: <span class='cls c0'>C0=(0/0)</span> "
                 "<span class='cls c1'>C1=(0/1)</span> "
                 "<span class='cls c2'>C2=(1/0)</span> "
                 "<span class='cls c3'>C3=(1/1)</span></span>";
        } else {
            o << "<span class='leg-item'><b>[b]</b>: bit de referencia &mdash; "
                 "[0]=no usado desde ultimo barrido &nbsp; [1]=usado</span>";
            if (res.has_hand) {
                std::string nm = (res.algo_name=="Reloj") ? "mano del reloj" : "frente de cola";
                o << "<span class='leg-item hand-leg'>&#9658; = posicion de la " << nm << "</span>";
            }
        }
        o << "</div>\n";
    }

    // Table
    o << "<div class='tbl-wrap'><table class='sim-table'>\n";

    // Header row = reference pages
    o << "<thead><tr><th class='lbl'>Ref.</th>";
    for (int i=0; i<n; i++) {
        const char* cls = res.fault_history[i] ? "fh" : "hh";
        o << "<th class='" << cls << "'>" << refs[i] << "</th>";
    }
    o << "</tr></thead>\n<tbody>\n";

    // Frame rows
    for (int f=0; f<nf; f++) {
        o << "<tr><td class='lbl'>M[" << f << "]</td>";
        for (int i=0; i<n; i++) {
            int pg = res.table_history[i][f];
            const BitState& bs = res.bits_history[i][f];

            // Detect changed frame (fault + frame value changed)
            bool changed = res.fault_history[i] &&
                           ((i==0 && pg!=-1) || (i>0 && pg!=res.table_history[i-1][f]));

            // Hand indicator: for Clock, highlight the frame the hand will look at NEXT
            bool is_hand = res.has_hand && (res.hand_history[i] == f);

            std::string cls = "fc";
            if (changed)  cls += " chg";
            if (is_hand)  cls += " hnd";

            o << "<td class='" << cls << "'";

            // NRU class tooltip
            if (res.is_nru && pg != -1)
                o << " title='Clase NRU: C" << nru_class(bs.R,bs.M) << "'";

            o << ">";

            if (pg == -1) {
                o << "<span class='ep'>-</span>";
            } else {
                if (is_hand) o << "<span class='har'>&#9658;</span>";
                o << pg;
                if (res.has_bits) {
                    o << "<span class='bi'>";
                    if (res.is_nru) {
                        o << "(<span class='r" << bs.R << "'>" << bs.R << "</span>"
                          << "/<span class='m" << bs.M << "'>" << bs.M << "</span>)";
                    } else {
                        o << "[<span class='r" << bs.R << "'>" << bs.R << "</span>]";
                    }
                    o << "</span>";
                    // NRU class badge
                    if (res.is_nru)
                        o << "<span class='cls c" << nru_class(bs.R,bs.M) << "'>"
                          << "C" << nru_class(bs.R,bs.M) << "</span>";
                }
            }
            o << "</td>";
        }
        o << "</tr>\n";
    }

    // Hand row (Clock / Segunda Oportunidad)
    if (res.has_hand) {
        std::string lbl = (res.algo_name=="Reloj") ? "Mano &#9201;" : "Frente &#8250;";
        o << "<tr class='hand-row'><td class='lbl'>" << lbl << "</td>";
        for (int i=0; i<n; i++) {
            std::string c = (res.hand_history[i]>=0)
                            ? ("&#9658;M[" + std::to_string(res.hand_history[i]) + "]")
                            : "-";
            o << "<td class='hpos'>" << c << "</td>";
        }
        o << "</tr>\n";
    }

    // F / H row
    o << "<tr class='status-row'><td class='lbl'>F/H</td>";
    for (int i=0; i<n; i++) {
        if (res.fault_history[i])
            o << "<td class='fc-cell'><span class='fbadge'>F</span></td>";
        else
            o << "<td class='hc-cell'><span class='hbadge'>H</span></td>";
    }
    o << "</tr>\n";

    o << "</tbody></table></div>\n";

    // Metrics cards
    o << "<div class='metrics'>\n"
      << "  <div class='mc'><div class='ml'>Fallos (interrupciones)</div>"
         "<div class='mv'>" << res.page_faults << "</div></div>\n"
      << "  <div class='mc'><div class='ml'>Aciertos</div>"
         "<div class='mv'>" << res.hits << "</div></div>\n"
      << "  <div class='mc'><div class='ml'>Tasa de fallos</div>"
         "<div class='mv'>" << std::fixed << std::setprecision(2) << fr << "%</div></div>\n"
      << "  <div class='mc'><div class='ml'>Tasa de aciertos</div>"
         "<div class='mv'>" << std::fixed << std::setprecision(2) << hr << "%</div></div>\n"
      << "  <div class='mc'><div class='ml'>Tiempo CPU</div>"
         "<div class='mv'>" << std::fixed << std::setprecision(3) << res.time_ms << " ms</div></div>\n"
      << "  <div class='mc'><div class='ml'>Llamadas al SO</div>"
         "<div class='mv'>" << res.page_faults << "</div></div>\n"
      << "</div>\n";

    o << "</section>\n";
    return o.str();
}

// Comparison table HTML
static std::string comparison_html(const std::vector<Result>& results) {
    if (results.size() < 2) return "";
    std::ostringstream o;
    o << "<section class='algo-section'>\n"
      << "<h2 class='algo-title'>Comparativa de todos los algoritmos</h2>\n"
      << "<div class='tbl-wrap'><table class='cmp-table'>\n"
      << "<thead><tr>"
         "<th>Algoritmo</th><th>Fallos</th><th>Aciertos</th>"
         "<th>Tasa Fallos</th><th>Tasa Aciertos</th><th>Tiempo (ms)</th>"
         "</tr></thead>\n<tbody>\n";

    int min_f = std::numeric_limits<int>::max(), max_f = -1;
    for (auto& r : results) {
        min_f = std::min(min_f, r.page_faults);
        max_f = std::max(max_f, r.page_faults);
    }

    for (auto& r : results) {
        int tot = r.page_faults + r.hits;
        double fr = tot>0 ? 100.0*r.page_faults/tot : 0.0;
        double hr = tot>0 ? 100.0*r.hits/tot : 0.0;
        std::string row_cls = "";
        if (r.page_faults == min_f) row_cls = " class='best-row'";
        if (r.page_faults == max_f && min_f!=max_f) row_cls = " class='worst-row'";
        o << "<tr" << row_cls << ">"
          << "<td><b>" << html_esc(r.algo_name) << "</b></td>"
          << "<td>" << r.page_faults << "</td>"
          << "<td>" << r.hits << "</td>"
          << "<td>" << std::fixed << std::setprecision(2) << fr << "%</td>"
          << "<td>" << std::fixed << std::setprecision(2) << hr << "%</td>"
          << "<td>" << std::fixed << std::setprecision(3) << r.time_ms << "</td>"
          << "</tr>\n";
    }
    o << "</tbody></table></div>\n"
      << "<p class='note'>"
         "<span class='best-row-leg'>Verde</span> = menor fallos (mejor). "
         "<span class='worst-row-leg'>Rojo</span> = mayor fallos (peor).</p>\n"
      << "</section>\n";
    return o.str();
}

// OS Concepts section
static std::string os_concepts_html(int reset_period) {
    std::ostringstream o;
    o << "<section class='algo-section os-section'>\n"
      << "<h2 class='algo-title'>Conceptos de Sistemas Operativos</h2>\n"
      << "<div class='os-grid'>\n";

    // Card helper lambda equivalent via string
    auto card = [&](const std::string& icon, const std::string& title, const std::string& body) {
        o << "<div class='os-card'><h3>" << icon << " " << title << "</h3>"
          << "<p>" << body << "</p></div>\n";
    };

    card("&#9889;", "Fallo de pagina (Page Fault)",
         "Interrupcion de hardware generada por la MMU cuando se accede a una pagina "
         "marcada como <em>no presente</em> en la tabla de paginas. El procesador guarda "
         "el contexto del proceso y transfiere control al <strong>manejador de fallos de "
         "pagina</strong> del SO (ISR #14 en x86).");

    card("&#128222;", "Llamadas al sistema (System Calls)",
         "Cada fallo genera una llamada implicita al SO: <code>do_page_fault()</code> "
         "(Linux). El SO determina si la pagina esta en swap o si es un acceso invalido. "
         "APIs relacionadas: <code>mmap()</code>, <code>munmap()</code>, <code>mprotect()</code>, "
         "<code>brk()</code>.");

    card("&#9201;", "Temporizador e interrupciones periodicas",
         "El SO usa una interrupcion de temporizador (timer interrupt) para limpiar "
         "periodicamente los bits R de las paginas en memoria. En este simulador el reset "
         "ocurre cada <strong>" + std::to_string(reset_period) + " referencias</strong> "
         "(configurable). Esto evita que paginas antiguas acumulen R=1 indefinidamente.");

    card("&#128193;", "Tabla de paginas y TLB",
         "El hardware usa una <strong>tabla de paginas</strong> (estructura del SO) para "
         "traducir direcciones virtuales a fisicas. La <strong>TLB</strong> (Translation "
         "Lookaside Buffer) es un cache del procesador para acelerar esta traduccion. "
         "Un <em>acierto</em> = TLB hit. Un <em>fallo</em> = TLB miss + potencial page fault.");

    card("&#128190;", "Recursos del sistema",
         "<strong>Marcos (frames)</strong>: unidades de memoria fisica RAM. "
         "<strong>Paginas (pages)</strong>: unidades del espacio de direcciones virtual del proceso. "
         "<strong>Swap</strong>: area en disco secundario donde residen paginas expulsadas. "
         "El numero de marcos disponibles determina la presion de memoria.");

    card("&#128203;", "Bits R y M (Dirty bit)",
         "Bit <strong>R</strong> (Referenced): puesto a 1 por la MMU en cualquier acceso. "
         "Bit <strong>M</strong> (Modified/Dirty): puesto a 1 por la MMU en escrituras. "
         "Si M=1 al expulsar la pagina, el SO debe escribirla al disco antes de liberarla "
         "(write-back), lo que implica una <em>llamada al sistema de I/O adicional</em>.");

    card("&#9878;", "Clases NRU",
         "<table style='border-collapse:collapse;font-size:.85em;width:100%'>"
         "<tr style='background:#e2e8f0'><th style='padding:3px 6px'>Clase</th><th>R</th><th>M</th><th>Significado</th></tr>"
         "<tr><td class='c0' style='text-align:center;padding:2px 6px'>C0</td><td>0</td><td>0</td><td>No usada, limpia</td></tr>"
         "<tr><td class='c1' style='text-align:center;padding:2px 6px'>C1</td><td>0</td><td>1</td><td>No usada, sucia</td></tr>"
         "<tr><td class='c2' style='text-align:center;padding:2px 6px'>C2</td><td>1</td><td>0</td><td>Usada, limpia</td></tr>"
         "<tr><td class='c3' style='text-align:center;padding:2px 6px'>C3</td><td>1</td><td>1</td><td>Usada, sucia</td></tr>"
         "</table>");

    card("&#128260;", "Flujo completo de un fallo de pagina",
         "<code>Proceso accede a dir. virtual &rarr; MMU busca en TLB &rarr; "
         "TLB miss &rarr; MMU consulta tabla de paginas &rarr; pagina ausente "
         "&rarr; Page Fault (INT 14) &rarr; OS selecciona victima (algoritmo) "
         "&rarr; [si M=1: escribe victima al disco] &rarr; carga pagina solicitada "
         "&rarr; actualiza tabla de paginas + TLB &rarr; reanuda proceso</code>");

    o << "</div>\n</section>\n";
    return o.str();
}

// Full HTML file
static const char* CSS = R"CSS(
*{box-sizing:border-box;margin:0;padding:0}
body{font-family:'Segoe UI',Arial,sans-serif;background:#f0f4f8;color:#2d3748;padding:20px}
.container{max-width:99%;margin:0 auto}
h1{font-size:1.7rem;font-weight:800;color:#1a202c;margin-bottom:4px}
.subtitle{color:#718096;font-size:.85rem;margin-bottom:20px}
.infobar{background:#ebf8ff;border:1px solid #bee3f8;border-radius:8px;padding:14px 18px;
  margin-bottom:22px;font-size:.87rem;color:#2b6cb0;display:flex;flex-wrap:wrap;gap:14px}
.infobar b{color:#1a365d}
.algo-section{background:#fff;border-radius:12px;
  box-shadow:0 1px 6px rgba(0,0,0,.08);padding:22px 24px;margin-bottom:26px}
.algo-title{font-size:1.25rem;font-weight:700;color:#1a202c;
  border-bottom:2px solid #e2e8f0;padding-bottom:8px;margin-bottom:10px}
.algo-desc{font-size:.84rem;color:#4a5568;line-height:1.55;
  background:#f7fafc;border-left:3px solid #4299e1;
  padding:8px 12px;border-radius:0 6px 6px 0;margin-bottom:14px}
.legend{display:flex;flex-wrap:wrap;gap:10px;font-size:.78rem;
  color:#4a5568;margin-bottom:12px}
.leg-item{background:#f7fafc;border:1px solid #e2e8f0;
  border-radius:4px;padding:3px 8px}
.hand-leg{background:#fff9db;border-color:#f6e05e}
.tbl-wrap{overflow-x:auto;margin-bottom:18px}
.sim-table{border-collapse:collapse;font-family:'Courier New',monospace;
  font-size:.82rem;white-space:nowrap}
.sim-table th,.sim-table td{border:1px solid #e2e8f0;padding:5px 8px;
  text-align:center;min-width:54px}
.sim-table .lbl{background:#f7fafc;font-weight:600;text-align:right;
  position:sticky;left:0;z-index:2;padding-right:10px;
  min-width:90px;border-right:2px solid #cbd5e0}
.fh{background:#fed7d7;color:#9b2335;font-weight:700}
.hh{background:#c6f6d5;color:#276749;font-weight:700}
.fc{background:#fff}
.chg{background:#fefcbf!important;border:2px solid #d69e2e!important}
.hnd{background:#ebf8ff!important;border-left:3px solid #3182ce!important}
.hand-row td{background:#fffff0;font-style:italic;font-size:.75rem;color:#975a16}
.hpos{color:#2b6cb0;font-weight:600}
.status-row td{font-weight:700}
.fc-cell{background:#fff5f5}
.hc-cell{background:#f0fff4}
.fbadge{background:#fc8181;color:#fff;padding:1px 5px;border-radius:4px;font-size:.8rem}
.hbadge{background:#68d391;color:#fff;padding:1px 5px;border-radius:4px;font-size:.8rem}
.ep{color:#a0aec0}
.bi{font-size:.68rem;color:#718096}
.har{color:#3182ce;font-size:.75rem;margin-right:1px}
.r0{color:#a0aec0}.r1{color:#2b6cb0;font-weight:700}
.m0{color:#a0aec0}.m1{color:#c53030;font-weight:700}
.cls{display:inline-block;font-size:.6rem;padding:0 3px;
  border-radius:3px;margin-left:2px;font-weight:700}
.c0{background:#e2e8f0;color:#4a5568}
.c1{background:#feebc8;color:#744210}
.c2{background:#bee3f8;color:#2a4365}
.c3{background:#fed7d7;color:#822727}
.metrics{display:flex;flex-wrap:wrap;gap:10px;margin-top:4px}
.mc{background:#f7fafc;border:1px solid #e2e8f0;border-radius:8px;
  padding:10px 14px;min-width:130px}
.ml{font-size:.72rem;color:#718096;margin-bottom:3px}
.mv{font-size:1.2rem;font-weight:700;color:#1a202c}
.cmp-table{border-collapse:collapse;width:100%}
.cmp-table th,.cmp-table td{border:1px solid #e2e8f0;padding:9px 14px;text-align:left}
.cmp-table thead{background:#2d3748;color:#fff}
.cmp-table tbody tr:nth-child(even){background:#f7fafc}
.best-row{background:#c6f6d5!important;font-weight:700}
.worst-row{background:#fed7d7!important}
.best-row-leg{background:#c6f6d5;padding:1px 6px;border-radius:3px;font-weight:700}
.worst-row-leg{background:#fed7d7;padding:1px 6px;border-radius:3px}
.note{font-size:.8rem;color:#718096;margin-top:10px}
.os-section h2{margin-bottom:14px}
.os-grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(270px,1fr));gap:14px}
.os-card{background:#f7fafc;border-radius:8px;padding:14px;
  border-left:4px solid #4299e1}
.os-card h3{font-size:.9rem;font-weight:700;color:#2b6cb0;margin-bottom:6px}
.os-card p,.os-card code{font-size:.8rem;color:#4a5568;line-height:1.5}
.os-card code{display:block;background:#e2e8f0;border-radius:4px;
  padding:6px 8px;font-family:'Courier New',monospace;margin-top:6px;
  font-size:.75rem;color:#2d3748}
.toc{background:#fff;border-radius:8px;padding:14px 18px;
  margin-bottom:22px;box-shadow:0 1px 4px rgba(0,0,0,.06)}
.toc h3{font-size:.9rem;font-weight:700;margin-bottom:8px;color:#4a5568}
.toc a{color:#4299e1;text-decoration:none;font-size:.84rem;margin-right:14px}
.toc a:hover{text-decoration:underline}
@media(max-width:600px){body{padding:10px}.algo-section{padding:14px}}
)CSS";

void write_html(const std::string& path,
                const std::vector<Result>& results,
                const Pages& refs,
                int num_frames,
                int reset_period,
                const std::vector<bool>& writes) {
    std::ofstream f(path);
    if (!f) { std::cerr << "No se pudo crear " << path << "\n"; return; }

    int n = (int)refs.size();
    int tot_refs = n;

    // Count writes
    int nw = 0;
    for (bool w : writes) if (w) nw++;

    f << "<!DOCTYPE html>\n<html lang='es'>\n<head>\n"
      << "<meta charset='UTF-8'>\n"
      << "<meta name='viewport' content='width=device-width,initial-scale=1'>\n"
      << "<title>Simulador de Reemplazo de Paginas</title>\n"
      << "<style>" << CSS << "</style>\n"
      << "</head>\n<body>\n<div class='container'>\n"
      << "<h1>Simulador de Reemplazo de Paginas</h1>\n"
      << "<p class='subtitle'>Sistemas Operativos &mdash; Gestion de memoria virtual</p>\n";

    // Info bar
    f << "<div class='infobar'>"
      << "<span><b>Cadena de referencias:</b> ";
    for (int i=0; i<n; i++) {
        f << refs[i];
        if (i<n-1) f << " ";
    }
    f << " (" << n << " refs)</span>"
      << "<span><b>Marcos:</b> " << num_frames << "</span>"
      << "<span><b>Lecturas:</b> " << n-nw
      << " &nbsp; <b>Escrituras:</b> " << nw << "</span>"
      << "<span><b>Reset R cada:</b> " << reset_period << " refs</span>"
      << "</div>\n";

    // TOC
    if (results.size() > 1) {
        f << "<nav class='toc'><h3>Algoritmos simulados:</h3>";
        for (auto& r : results)
            f << "<a href='#" << html_esc(r.algo_name) << "'>" << html_esc(r.algo_name) << "</a>";
        f << "<a href='#comparativa'>Comparativa</a>";
        f << "<a href='#os'>Conceptos SO</a>";
        f << "</nav>\n";
    }

    // Algorithm sections
    for (auto& r : results)
        f << result_to_html(r, refs);

    // Comparison
    if (results.size() > 1)
        f << "<span id='comparativa'></span>" << comparison_html(results);

    // OS concepts
    f << "<span id='os'></span>" << os_concepts_html(reset_period);

    f << "</div>\n</body>\n</html>\n";
    f.close();
}

void open_browser(const std::string& path) {
#ifdef _WIN32
    ShellExecuteA(nullptr, "open", path.c_str(), nullptr, nullptr, SW_SHOW);
#elif defined(__APPLE__)
    system(("open \"" + path + "\" &").c_str());
#else
    system(("xdg-open \"" + path + "\" &").c_str());
#endif
}

// ════════════════════════════════════════════════════════════════════════════
//  ALGORITHM REGISTRY
// ════════════════════════════════════════════════════════════════════════════
using AlgoFn = Result(*)(const Pages&, int, const std::vector<bool>&);

// NRU needs reset_period, wrap with lambda-like trick via global
static int g_reset_period = 4;

static Result nru_wrapper(const Pages& r, int nf, const std::vector<bool>& w) {
    return simulate_nru(r, nf, w, g_reset_period);
}

static const std::vector<std::string> NAMES = {
    "FIFO","Optimo","LRU","MFU","LFU","Reloj","Segunda Oportunidad","NRU"
};
static const std::vector<AlgoFn> ALGOS = {
    simulate_fifo, simulate_opt, simulate_lru,
    simulate_mfu,  simulate_lfu, simulate_clock,
    simulate_second_chance, nru_wrapper
};

// ════════════════════════════════════════════════════════════════════════════
//  COMPARISON CONSOLE TABLE
// ════════════════════════════════════════════════════════════════════════════
void print_comparison_console(const std::vector<Result>& results) {
    std::cout << "\n--- Comparativa ---\n";
    std::cout << std::left << std::setw(24) << "Algoritmo"
              << std::setw(9)  << "Fallos"
              << std::setw(10) << "Aciertos"
              << std::setw(14) << "Tasa Fallos"
              << "Tiempo (ms)\n";
    std::cout << std::string(65, '-') << "\n";
    for (auto& r : results) {
        int tot = r.page_faults + r.hits;
        double fr = tot>0 ? 100.0*r.page_faults/tot : 0.0;
        std::cout << std::left  << std::setw(24) << r.algo_name
                  << std::setw(9)  << r.page_faults
                  << std::setw(10) << r.hits
                  << std::setw(14) << (std::to_string((int)fr)+"."+
                                       std::to_string((int)((fr-(int)fr)*100))+"%")
                  << std::fixed << std::setprecision(3) << r.time_ms << "\n";
    }
}

// ════════════════════════════════════════════════════════════════════════════
//  MAIN
// ════════════════════════════════════════════════════════════════════════════
int main() {
#ifdef _WIN32
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001);
#endif

    std::cout << "=== Simulador de Reemplazo de Paginas ===\n"
              << "    (Sistemas Operativos - Memoria Virtual)\n\n";

    // ── Input: reference string ──
    Pages refs;
    std::cout << "Cadena de referencias (ej: 7 0 1 2 0 3): ";
    {
        std::string line;
        std::getline(std::cin, line);
        std::istringstream iss(line);
        int p; while (iss >> p) refs.push_back(p);
    }
    if (refs.empty()) { std::cerr << "Cadena vacia. Saliendo.\n"; return 1; }

    // ── Input: frames ──
    int num_frames;
    std::cout << "Numero de marcos: ";
    std::cin >> num_frames;
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    if (num_frames <= 0) { std::cerr << "Marcos invalidos.\n"; return 1; }

    // ── Input: access types (R/W) ──
    std::vector<bool> writes(refs.size(), false);
    std::cout << "Tipos de acceso (R=lectura, W=escritura, Enter=todo lectura)\n"
              << "Ej: R R W R W R (uno por referencia): ";
    {
        std::string line;
        std::getline(std::cin, line);
        if (!line.empty()) {
            std::istringstream iss(line);
            std::string tok; int idx=0;
            while (iss >> tok && idx < (int)refs.size()) {
                if (tok=="W" || tok=="w") writes[idx]=true;
                idx++;
            }
        }
    }

    // ── Input: NRU reset period ──
    std::cout << "Periodo de reset del bit R para NRU [" << g_reset_period << "]: ";
    {
        std::string line;
        std::getline(std::cin, line);
        if (!line.empty()) {
            try { int v=std::stoi(line); if(v>0) g_reset_period=v; } catch(...) {}
        }
    }
    std::cout << "  -> Reset del bit R cada " << g_reset_period << " referencias.\n";

    // Count writes
    int nw=0; for(bool w:writes) if(w) nw++;
    std::cout << "  -> " << refs.size()-nw << " lecturas, " << nw << " escrituras.\n\n";

    // HTML output path (current directory)
    std::string html_path = "simulador_output.html";

    // ── Menu loop ──
    int choice = -1;
    while (choice != 0) {
        std::cout << "\n--- Menu ---\n"
                  << " 1. FIFO\n"
                  << " 2. Optimo\n"
                  << " 3. LRU\n"
                  << " 4. MFU\n"
                  << " 5. LFU\n"
                  << " 6. Reloj\n"
                  << " 7. Segunda Oportunidad\n"
                  << " 8. NRU  (bits R/M, reset cada " << g_reset_period << " refs)\n"
                  << " 9. Ejecutar TODOS  -> HTML comparativo\n"
                  << " 0. Salir\n"
                  << "Opcion: ";
        std::cin >> choice;
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');

        if (choice >= 1 && choice <= 8) {
            int idx = choice - 1;
            Result r = ALGOS[idx](refs, num_frames, writes);
            print_console(r, refs, writes);
            write_html(html_path, {r}, refs, num_frames, g_reset_period, writes);
            std::cout << "\nHTML generado: " << html_path << "\n";
            open_browser(html_path);
        }
        else if (choice == 9) {
            std::vector<Result> all;
            all.reserve(8);
            for (int i=0; i<8; i++) {
                Result r = ALGOS[i](refs, num_frames, writes);
                print_console(r, refs, writes);
                std::cout.flush();
                all.push_back(std::move(r));
            }
            print_comparison_console(all);
            write_html(html_path, all, refs, num_frames, g_reset_period, writes);
            std::cout << "\nHTML generado: " << html_path << "\n";
            open_browser(html_path);
        }
        else if (choice != 0) {
            std::cout << "Opcion invalida.\n";
        }
    }
    std::cout << "Saliendo...\n";
    return 0;
}
