// Mangala motoru (Turk mangalasi kurallari) - kayit ve oyun sonu tablosu ile
// Derleme: g++ -O3 -std=c++17 mangala_bot.cpp -o mangala
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// ================= AYARLAR (istedigin gibi degistir) =================
int MAX_SURE_SANIYE = 10;        // her hamle icin en fazla dusunme (10 dk)
int TABLO_TAS = 20;               // kuyularda bu kadar veya az tas: KESIN bilinir
                                  // 16 ~30 MB, 18 ~87 MB, 20 ~230 MB, 22 ~550 MB
const int TT_BIT = 23;            // arama tablosu: 23 ~128 MB, 24 ~256 MB
const uint64_t KAYIT_ESIGI = 2000;  // bu kadar dugum suren cozumler kaydedilir
const char* KAYIT_DOSYASI = "mangala_kayit.txt";
// =====================================================================

// Tahta her zaman SIRADAKI oyuncunun gozunden tutulur:
// 0-5 kendi kuyulari, 6 kendi haznesi, 7-12 rakip kuyulari, 13 rakip haznesi
using Board = std::array<uint8_t, 14>;
const Board BASLANGIC = {4, 4, 4, 4, 4, 4, 0, 4, 4, 4, 4, 4, 4, 0};

struct Child {
    Board b;
    bool extra;
};

int sideSum(const Board& b, int from) {
    int s = 0;
    for (int i = from; i < from + 6; i++) s += b[i];
    return s;
}
int onBoard(const Board& b) { return sideSum(b, 0) + sideSum(b, 7); }
bool gameOver(const Board& b) { return onBoard(b) == 0; }

Child makeMove(Board b, int i) {
    int n = b[i], last = i;
    if (n == 1) {
        b[i] = 0;
        b[++last]++;
    } else {
        b[i] = 1;
        for (int k = 1; k < n; k++) {
            last = (last + 1) % 14;
            if (last == 13) last = 0;
            b[last]++;
        }
    }
    bool extra = (last == 6);
    if (last >= 7 && last <= 12 && b[last] % 2 == 0) {
        b[6] += b[last];
        b[last] = 0;
    } else if (last < 6 && b[last] == 1 && b[12 - last] > 0) {
        b[6] += b[12 - last] + 1;
        b[last] = b[12 - last] = 0;
    }
    int mine = sideSum(b, 0), opp = sideSum(b, 7);
    if (mine == 0 || opp == 0) {
        if (mine == 0) b[6] += opp;
        else b[13] += mine;
        for (int k = 0; k < 6; k++) b[k] = b[7 + k] = 0;
    }
    return {b, extra};
}

Board flip(const Board& b) {
    Board r;
    for (int i = 0; i < 14; i++) r[i] = b[(i + 7) % 14];
    return r;
}
int gainOf(const Board& from, const Board& to) {
    return (to[6] - from[6]) - (to[13] - from[13]);
}

// ---------------- Oyun sonu tablosu (geriye donuk cozum) ----------------
class Tablo {
    static constexpr int8_t BOS = -128;
    uint64_t ways[13][49] = {}, offset[50] = {};
    std::vector<int8_t> val;
    int limit = 0;

    size_t index(const Board& b, int s) const {
        uint64_t r = 0;
        int left = s;
        for (int i = 0; i < 11; i++) {
            int v = b[i < 6 ? i : i + 1];
            for (int x = 0; x < v; x++) r += ways[11 - i][left - x];
            left -= v;
        }
        return offset[s] + r;
    }

    // Dongu yok: her hamle ya tas azaltir ya da taslari ileri tasir
    int solve(const Board& b) {
        int s = onBoard(b);
        if (s == 0) return 0;
        int8_t& slot = val[index(b, s)];
        if (slot != BOS) return slot;
        int mine = sideSum(b, 0);
        if (mine == 0) return slot = s;
        if (mine == s) return slot = -s;
        int best = -127;
        for (int i = 0; i < 6; i++)
            if (b[i]) best = std::max(best, moveValue(b, i));
        return slot = (int8_t)best;
    }

    void generate(Board& b, int i, int left, int s) {
        int pos = i < 6 ? i : i + 1;
        if (i == 11) {
            b[pos] = left;
            solve(b);
            return;
        }
        for (int v = 0; v <= left; v++) {
            b[pos] = v;
            generate(b, i + 1, left - v, s);
        }
    }

public:
    bool has(const Board& b) const { return onBoard(b) <= limit; }
    int value(const Board& b) { return solve(b); }  // tas cinsinden
    int moveValue(const Board& b, int i) {
        Child c = makeMove(b, i);
        int g = gainOf(b, c.b);
        if (gameOver(c.b)) return g;
        return c.extra ? g + solve(c.b) : g - solve(flip(c.b));
    }

    void build(int n) {
        limit = std::max(0, std::min(n, 24));
        for (int r = 0; r <= 48; r++) ways[1][r] = 1;
        for (int k = 2; k <= 12; k++) {
            ways[k][0] = 1;
            for (int r = 1; r <= 48; r++) ways[k][r] = ways[k][r - 1] + ways[k - 1][r];
        }
        for (int s = 0; s <= limit; s++) offset[s + 1] = offset[s] + ways[12][s];
        val.assign(offset[limit + 1], BOS);

        std::string name = "mangala_sonoyun_" + std::to_string(limit) + ".bin";
        std::ifstream in(name, std::ios::binary);
        if (in && in.read((char*)val.data(), val.size())) {
            std::cout << "Oyun sonu tablosu yuklendi.\n";
            return;
        }
        std::fill(val.begin(), val.end(), BOS);
        std::cout << "Oyun sonu tablosu olusturuluyor (bir kereye mahsus)...\n";
        for (int s = 1; s <= limit; s++) {
            Board b = {};
            generate(b, 0, s, s);
            std::cout << "  " << s << "/" << limit << " tas tamam\r" << std::flush;
        }
        std::ofstream(name, std::ios::binary).write((char*)val.data(), val.size());
        std::cout << "\nTablo hazir: " << val.size() << " konum.\n";
    }
};

// ---------------- Kalici kayit ----------------
// value: bu konumdan sonra kazanilacak net tas farki (x100)
struct Record {
    int value, move, flag, solved, depth;
    long long budget;  // ms
};
enum Flag : uint8_t { EXACT, LOWER, UPPER };

class Kayit {
    std::unordered_map<std::string, Record> map;
    std::ofstream out;

    static std::string key(const Board& b) {
        std::string k(12, 0);
        for (int i = 0; i < 6; i++) k[i] = b[i], k[i + 6] = b[i + 7];
        return k;
    }
    static bool better(const Record& n, const Record& o) {
        if (o.solved && o.flag == EXACT) return false;
        if (n.solved) return true;
        return !o.solved && n.budget >= o.budget && n.depth >= o.depth;
    }

public:
    void load() {
        std::ifstream in(KAYIT_DOSYASI);
        std::string line;
        while (std::getline(in, line)) {
            std::istringstream ss(line);
            Board b = {};
            int x;
            bool ok = true;
            for (int i = 0; i < 12; i++) {
                if (!(ss >> x) || x < 0 || x > 48) { ok = false; break; }
                b[i < 6 ? i : i + 1] = x;
            }
            Record r;
            std::string end;
            if (ok && onBoard(b) <= 48 &&
                ss >> r.value >> r.move >> r.flag >> r.solved >> r.depth >> r.budget >> end &&
                end == ";" && r.move >= 0 && r.move < 6 && b[r.move])
                map[key(b)] = r;
        }
        in.close();
        out.open(KAYIT_DOSYASI, std::ios::app);
        out << "\n";  // yarim kalmis satir varsa ayir
        std::cout << "Kayitta " << map.size() << " konum var.\n";
    }
    const Record* find(const Board& b) const {
        if (map.empty()) return nullptr;
        auto it = map.find(key(b));
        return it == map.end() ? nullptr : &it->second;
    }
    void save(const Board& b, const Record& r) {
        std::string k = key(b);
        auto it = map.find(k);
        if (it != map.end() && !better(r, it->second)) return;
        map[k] = r;
        for (char c : k) out << (int)c << ' ';
        out << r.value << ' ' << r.move << ' ' << r.flag << ' ' << r.solved << ' '
            << r.depth << ' ' << r.budget << " ;" << std::endl;
    }
};

// ---------------- Arama ----------------
class Engine {
    static constexpr int INF = 30000;
    struct Entry {
        uint64_t key = 0;
        int16_t value = 0;
        uint8_t depth = 0, flag = 0, move = 0;
        bool solved = false;
    };

    std::vector<Entry> tt;
    uint64_t zob[12][49];
    uint64_t history[6] = {};
    uint64_t nodes = 0, heuristicLeaves = 0;
    std::chrono::steady_clock::time_point start;
    long long timeLimit = 1000;
    int rootBest = -1, rootHint = -1, rootValue = 0;
    bool stop = false;

    long long elapsed() const {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now() - start).count();
    }
    uint64_t hashOf(const Board& b) const {
        uint64_t h = 0;
        for (int i = 0; i < 6; i++) h ^= zob[i][b[i]] ^ zob[i + 6][b[i + 7]];
        return h;
    }

    static int evaluate(const Board& b) {
        int score = 30;
        for (int side = 0; side < 2; side++) {
            Board p = side ? flip(b) : b;
            int extras = 0, bestGain = 0;
            for (int i = 0; i < 6; i++) {
                if (!p[i]) continue;
                Child c = makeMove(p, i);
                extras += c.extra;
                bestGain = std::max(bestGain, c.b[6] - p[6] - (c.extra ? 1 : 0));
            }
            int v = extras * 45 + bestGain * 35 + sideSum(p, 0) * 4;
            score += side ? -v * 3 / 4 : v;
        }
        int bound = onBoard(b) * 100;
        return std::max(-bound, std::min(bound, score));
    }

    static bool cuts(int flag, int v, int alpha, int beta) {
        return flag == EXACT || (flag == LOWER && v >= beta) || (flag == UPPER && v <= alpha);
    }

    int search(const Board& b, int depth, int alpha, int beta, bool root) {
        if ((++nodes & 2047) == 0 && elapsed() >= timeLimit) stop = true;
        if (stop) return 0;
        int stones = onBoard(b);
        if (stones == 0) return 0;
        if (!root) {
            if (tablo.has(b)) return tablo.value(b) * 100;  // kesin bilgi
            // Bos dal budamasi: en fazla kuyulardaki tas kadar kazanilir/kaybedilir
            if (-stones * 100 >= beta) return -stones * 100;
            if (stones * 100 <= alpha) return stones * 100;
            if (depth >= 3) {
                const Record* r = kayit.find(b);
                if (r && r->solved && cuts(r->flag, r->value, alpha, beta)) return r->value;
            }
        }
        if (depth <= 0) {
            heuristicLeaves++;
            return evaluate(b);
        }

        uint64_t key = hashOf(b);
        Entry& e = tt[key & (tt.size() - 1)];
        int ttMove = -1;
        if (e.key == key) {
            ttMove = e.move;
            if (!root && (e.solved || e.depth >= depth) && cuts(e.flag, e.value, alpha, beta)) {
                if (!e.solved) heuristicLeaves++;
                return e.value;
            }
        }
        if (root && rootHint >= 0) ttMove = rootHint;

        struct Move { int pit, gain; bool extra; int64_t order; Board b; };
        Move moves[6];
        int count = 0;
        for (int i = 0; i < 6; i++) {
            if (!b[i]) continue;
            Child c = makeMove(b, i);
            int gain = gainOf(b, c.b);
            int64_t order = std::min<uint64_t>(history[i], 999999);
            order += (int64_t)gain * 1000000;
            if (c.extra) order += 100000000 + i * 1000000;
            if (i == ttMove) order += 10000000000LL;
            Move mv = {i, gain * 100, c.extra, order, c.b};
            int j = count++;
            while (j > 0 && moves[j - 1].order < order) moves[j] = moves[j - 1], j--;
            moves[j] = mv;
        }

        uint64_t before = heuristicLeaves, nodesBefore = nodes;
        int best = -INF, bestMove = moves[0].pit, origAlpha = alpha;

        for (int m = 0; m < count; m++) {
            const Move& mv = moves[m];
            auto value = [&](int a, int bt) {
                if (mv.extra)
                    return mv.gain + search(mv.b, depth, a - mv.gain, bt - mv.gain, false);
                return mv.gain - search(flip(mv.b), depth - 1, mv.gain - bt, mv.gain - a, false);
            };
            int v;
            if (m == 0) v = value(alpha, beta);
            else {
                v = value(alpha, alpha + 1);
                if (v > alpha && v < beta) v = value(alpha, beta);
            }
            if (stop) return 0;
            if (v > best) {
                best = v;
                bestMove = mv.pit;
                if (root) rootBest = bestMove, rootValue = v;
            }
            alpha = std::max(alpha, v);
            if (alpha >= beta) {
                history[mv.pit] += depth * depth;
                break;
            }
        }

        uint8_t flag = best <= origAlpha ? UPPER : best >= beta ? LOWER : EXACT;
        bool solved = heuristicLeaves == before;
        e = {key, (int16_t)best, (uint8_t)depth, flag, (uint8_t)bestMove, solved};
        if (solved && !root && nodes - nodesBefore >= KAYIT_ESIGI)
            kayit.save(b, {best, bestMove, flag, 1, depth, timeLimit});
        return best;
    }

public:
    Tablo tablo;
    Kayit kayit;

    Engine() : tt(1 << TT_BIT) {
        std::mt19937_64 rng(12345);
        for (auto& row : zob)
            for (auto& z : row) z = rng();
    }

    int bestMove(const Board& b, long long ms, bool verbose = true) {
        // 1) Oyun sonu tablosu: aninda ve kusursuz
        if (tablo.has(b)) {
            int best = -999, pit = -1;
            for (int i = 0; i < 6; i++)
                if (b[i] && tablo.moveValue(b, i) > best) best = tablo.moveValue(b, i), pit = i;
            if (verbose)
                std::cout << "  [TABLO] KESIN sonuc, tas farki: " << b[6] - b[13] + best << "\n";
            return pit;
        }
        // 2) Kayit: cozulmusse veya en az bu kadar dusunulmusse dogrudan oyna
        const Record* r = kayit.find(b);
        if (r && r->flag == EXACT && (r->solved || r->budget >= ms)) {
            if (verbose)
                std::cout << "  [KAYIT] " << (r->solved ? "KESIN" : "onceki analiz")
                          << ", tas farki: " << b[6] - b[13] + r->value / 100.0 << "\n";
            return r->move;
        }
        // 3) Normal dusun
        start = std::chrono::steady_clock::now();
        timeLimit = ms;
        stop = false;
        nodes = 0;
        rootHint = r ? r->move : -1;
        int chosen = rootHint;
        if (chosen < 0)
            for (int i = 0; i < 6; i++)
                if (b[i]) chosen = i;
        int value = 0, doneDepth = 0;
        bool solved = false;

        for (int depth = 1; depth <= 200 && !solved; depth++) {
            heuristicLeaves = 0;
            rootBest = -1;
            search(b, depth, -INF, INF, true);
            if (stop) {  // yarim derinlikte bitirilen hamleler yine gecerli
                if (rootBest >= 0) chosen = rootBest, value = rootValue;
                break;
            }
            chosen = rootHint = rootBest;
            value = rootValue;
            doneDepth = depth;
            solved = heuristicLeaves == 0;
            if (verbose)[[maybe_unused]]bool a=true;
                //std::cout << "  derinlik " << depth << "  fark " << b[6] - b[13] + value / 100.0
                          //<< (solved ? " (KESIN)" : "") << "  hamle " << chosen + 1
                          //<< "  sure " << elapsed() / 1000.0 << " sn" << std::endl;
        }
        if (doneDepth) kayit.save(b, {value, chosen, EXACT, solved, std::min(doneDepth, 255), ms});
        return chosen;
    }
};

// ---------------- Kayit modu ----------------
// Baslangictan itibaren acilis agacini gezer: botun sirasinda en iyi hamle,
// rakibin sirasinda TUM cevaplar. Ctrl+C ile durdur, sonra kaldigi yerden surer.
void study(Engine& engine) {
    struct Node { Board b; bool ours; };
    std::deque<Node> queue = {{BASLANGIC, true}, {BASLANGIC, false}};
    std::unordered_set<std::string> seen;
    size_t done = 0;
    while (!queue.empty()) {
        Node n = queue.front();
        queue.pop_front();
        std::string k(n.b.begin(), n.b.end());
        k += n.ours;
        if (gameOver(n.b) || engine.tablo.has(n.b) || !seen.insert(k).second) continue;

        auto push = [&](int pit, bool ours) {
            Child c = makeMove(n.b, pit);
            queue.push_back({c.extra ? c.b : flip(c.b), c.extra ? ours : !ours});
        };
        if (n.ours) {
            std::cout << "\nKonum " << ++done << " (kuyrukta " << queue.size() << ")\n";
            push(engine.bestMove(n.b, MAX_SURE_SANIYE * 1000LL), true);
        } else {
            for (int i = 0; i < 6; i++)
                if (n.b[i]) push(i, false);
        }
    }
    std::cout << "Acilis agaci tamamlandi.\n";
}

void print(const Board& cur, bool botTurn) {
	return;
    Board b = botTurn ? flip(cur) : cur;
    std::cout << "\n          BOT\n     ";
    for (int i = 12; i >= 7; i--) std::cout << (b[i] < 10 ? " " : "") << (int)b[i] << " ";
    std::cout << "\n [" << (int)b[13] << "]" << std::string(20, ' ') << "[" << (int)b[6] << "]\n     ";
    for (int i = 0; i < 6; i++) std::cout << (b[i] < 10 ? " " : "") << (int)b[i] << " ";
    std::cout << "\n      1  2  3  4  5  6   <- SEN\n\n";
}

int readInt(const std::string& prompt, int lo, int hi) {
    while (true) {
        std::cout << prompt;
        std::string s;
        if (!std::getline(std::cin, s)) std::exit(0);
        int x = std::atoi(s.c_str());
        if (x >= lo && x <= hi) return x;
    }
}

void play(Engine& engine) {
    Board b = BASLANGIC;
    bool botTurn = readInt("Kim baslasin? (1: sen, 2: bot): ", 1, 2) == 2;
    while (!gameOver(b)) {
        print(b, botTurn);
        int pit;
        if (botTurn) {
        	std::cout<<"\n\n"<<std::flush;
            std::cout << "Bot dusunuyor...\n";
            pit = engine.bestMove(b, MAX_SURE_SANIYE * 1000LL);
            std::cout << "Bot " << pit + 1 << ". kuyusunu oynadi.\n";
            std::cin.ignore();
            std::cin.ignore();
        } else {
            do pit = readInt("Kuyu sec (1-6): ", 1, 6) - 1;
            while (!b[pit]);
            std::cout<<"\n\n"<<std::flush;
        }
        Child c = makeMove(b, pit);
        b = c.b;
        if (!c.extra) b = flip(b), botTurn = !botTurn;
        else if (!gameOver(b)) std::cout << "Tekrar oynama hakki!\n";
    }
    print(b, botTurn);
    int you = botTurn ? b[13] : b[6], bot = 48 - you;
    std::cout << "Sen: " << you << "  Bot: " << bot << "  -> "
              << (you > bot ? "Kazandin!" : you < bot ? "Bot kazandi." : "Berabere.") << "\n";
}

int main() {
    static Engine engine;
    engine.tablo.build(TABLO_TAS);
    engine.kayit.load();
    if (readInt("1: Mac  2: Kayit modu (cozmeye calis): ", 1, 2) == 1) play(engine);
    else study(engine);
}
