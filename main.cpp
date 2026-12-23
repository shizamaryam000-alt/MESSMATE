// MessLink stage 1: C++ server + SQLite database + accounts with roles.
#include "httplib.h"
#include "sqlite3.h"
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <stdexcept>
#include <vector>
using namespace std;

const int MEAL_CREDITS[3] = {167, 200, 301}; // breakfast, lunch, dinner (estimated split)
const int CUTOFF_HOURS = 3;
const int MEAL_HOURS[3] = {7, 12, 19};   // breakfast, lunch, dinner

// ---------- SHA-256 (used to hash passwords) ----------
string sha256(const string& msg) {
    static const uint32_t k[64] = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
    uint32_t h[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    string d = msg;
    d += (char)0x80;
    while (d.size() % 64 != 56) d += (char)0;
    uint64_t bits = (uint64_t)msg.size() * 8;
    for (int i = 7; i >= 0; i--) d += (char)((bits >> (i * 8)) & 0xff);
    auto rotr = [](uint32_t x, int n) { return (x >> n) | (x << (32 - n)); };
    for (size_t off = 0; off < d.size(); off += 64) {
        uint32_t w[64];
        for (int i = 0; i < 16; i++)
            w[i] = ((uint8_t)d[off+i*4] << 24) | ((uint8_t)d[off+i*4+1] << 16) |
                   ((uint8_t)d[off+i*4+2] << 8) | (uint8_t)d[off+i*4+3];
        for (int i = 16; i < 64; i++) {
            uint32_t s0 = rotr(w[i-15],7) ^ rotr(w[i-15],18) ^ (w[i-15] >> 3);
            uint32_t s1 = rotr(w[i-2],17) ^ rotr(w[i-2],19) ^ (w[i-2] >> 10);
            w[i] = w[i-16] + s0 + w[i-7] + s1;
        }
        uint32_t a=h[0],b=h[1],c=h[2],dd=h[3],e=h[4],f=h[5],g=h[6],hh=h[7];
        for (int i = 0; i < 64; i++) {
            uint32_t t1 = hh + (rotr(e,6)^rotr(e,11)^rotr(e,25)) + ((e&f)^(~e&g)) + k[i] + w[i];
            uint32_t t2 = (rotr(a,2)^rotr(a,13)^rotr(a,22)) + ((a&b)^(a&c)^(b&c));
            hh=g; g=f; f=e; e=dd+t1; dd=c; c=b; b=a; a=t1+t2;
        }
        h[0]+=a; h[1]+=b; h[2]+=c; h[3]+=dd; h[4]+=e; h[5]+=f; h[6]+=g; h[7]+=hh;
    }
    char out[65];
    for (int i = 0; i < 8; i++) snprintf(out + i * 8, 9, "%08x", h[i]);
    return string(out);
}

string randomHex(int bytes) {
    static mt19937_64 gen{random_device{}()};
    string s;
    char buf[3];
    for (int i = 0; i < bytes; i++) { snprintf(buf, 3, "%02x", (unsigned)(gen() & 0xff)); s += buf; }
    return s;
}

string esc(const string& s) {            // makes text safe inside JSON
    string o;
    for (char c : s) { if (c == '"' || c == '\\') o += '\\'; if (c >= 32) o += c; }
    return o;
}

// ---------- Database wrapper ----------
class Database {
    sqlite3* db = nullptr;
public:
    Database(const string& path) {
        if (sqlite3_open(path.c_str(), &db)) throw runtime_error("Cannot open database.");
    }
    ~Database() { sqlite3_close(db); }
    vector<vector<string>> query(const string& sql, const vector<string>& params = {}) {
        sqlite3_stmt* st = nullptr;
        if (sqlite3_prepare_v2(db, sql.c_str(), -1, &st, nullptr) != SQLITE_OK)
            throw runtime_error(sqlite3_errmsg(db));
        for (size_t i = 0; i < params.size(); i++)
            sqlite3_bind_text(st, (int)i + 1, params[i].c_str(), -1, SQLITE_TRANSIENT);
        vector<vector<string>> rows;
        int rc;
        while ((rc = sqlite3_step(st)) == SQLITE_ROW) {
            vector<string> r;
            for (int c = 0; c < sqlite3_column_count(st); c++) {
                const unsigned char* t = sqlite3_column_text(st, c);
                r.push_back(t ? (const char*)t : "");
            }
            rows.push_back(r);
        }
        sqlite3_finalize(st);
        if (rc != SQLITE_DONE) throw runtime_error(sqlite3_errmsg(db));
        return rows;
    }
};

// ---------- Users: base class and three roles ----------
class User {
protected:
    string id, name;
public:
    User(string i, string n) : id(i), name(n) {}
    virtual string role() const = 0;     // abstract
    string getId() const { return id; }
    string getName() const { return name; }
    virtual ~User() {}
};
class Student : public User { public: using User::User; string role() const override { return "student"; } };
class Staff   : public User { public: using User::User; string role() const override { return "staff"; } };
class Admin   : public User { public: using User::User; string role() const override { return "admin"; } };

unique_ptr<User> makeUser(const string& id, const string& name, const string& role) {
    if (role == "admin") return make_unique<Admin>(id, name);
    if (role == "staff") return make_unique<Staff>(id, name);
    return make_unique<Student>(id, name);
}

// ---------- Manager ----------
class MessLink {
    Database db;
    map<string, string> sessions;        // token -> user id
    mutex lockObj;

    void addUser(const string& id, const string& name, const string& role, const string& pw) {
        string salt = randomHex(8);
        db.query("INSERT INTO users(id,name,role,salt,hash) VALUES(?,?,?,?,?)",
                 {id, name, role, salt, sha256(salt + pw)});
    }

    unique_ptr<User> userFor(const string& token) {
        auto it = sessions.find(token);
        if (it == sessions.end()) throw runtime_error("Please sign in again.");
        auto r = db.query("SELECT id,name,role FROM users WHERE id=?", {it->second});
        if (r.empty()) throw runtime_error("Please sign in again.");
        return makeUser(r[0][0], r[0][1], r[0][2]);
    }

    string state(const User& u, const string& token) {
        auto rows = db.query("SELECT meal_date,meal FROM cancellation_records WHERE user_id=?", {u.getId()});
        string keys;
        int totalRefund = 0;
        for (auto& r : rows) {
            keys += (keys.empty() ? "" : ",") + string("\"") + r[0] + "-" + r[1] + "\"";
            int meal = stoi(r[1]);
            if (meal >= 0 && meal < 3) totalRefund += MEAL_CREDITS[meal];
        }
        return "{\"ok\":true,\"token\":\"" + token + "\",\"id\":\"" + esc(u.getId()) + "\",\"name\":\"" +
               esc(u.getName()) + "\",\"role\":\"" + u.role() + "\",\"refund\":" +
               to_string(totalRefund) + ",\"cancelled\":[" + keys + "]}";
    }

    static void parseKey(const string& key, string& mealDate, int& meal) {
        int y=0,mo=0,d=0;
        if (sscanf(key.c_str(), "%4d-%2d-%2d-%d", &y, &mo, &d, &meal) != 4 || mo < 1 || mo > 12 || d < 1 || d > 31 || meal < 0 || meal > 2)
            throw invalid_argument("Invalid meal date.");
        tm t = {}; t.tm_year=y-1900; t.tm_mon=mo-1; t.tm_mday=d; t.tm_isdst=-1;
        mktime(&t);
        if (t.tm_year!=y-1900 || t.tm_mon!=mo-1 || t.tm_mday!=d) throw invalid_argument("Invalid meal date.");
        char buf[11]; snprintf(buf,sizeof(buf),"%04d-%02d-%02d",y,mo,d); mealDate=buf;
    }
    static bool isClosed(const string& mealDate, int meal) {
        int y=0,mo=0,d=0; sscanf(mealDate.c_str(), "%4d-%2d-%2d", &y, &mo, &d);
        tm t = {}; t.tm_year=y-1900; t.tm_mon=mo-1; t.tm_mday=d;
        t.tm_hour=MEAL_HOURS[meal]; t.tm_isdst=-1;
        return time(nullptr) >= mktime(&t) - CUTOFF_HOURS * 3600;
    }

    string change(const string& token, const string& key, bool cancel) {
        lock_guard<mutex> lk(lockObj);
        auto u = userFor(token);
        if (u->role() != "student") throw runtime_error("Only students can change meals.");
        string mealDate; int m;
        parseKey(key, mealDate, m);
        if (isClosed(mealDate, m)) throw runtime_error("Too late: this meal closes 3 hours before it starts.");
        vector<string> p = {u->getId(), mealDate, to_string(m)};
        db.query(cancel ? "INSERT OR IGNORE INTO cancellation_records(user_id,meal_date,meal) VALUES(?,?,?)"
                        : "DELETE FROM cancellation_records WHERE user_id=? AND meal_date=? AND meal=?", p);
        return state(*u, token);
    }

public:
    string adminOnly(const string& token) {
        auto u=userFor(token); if(u->role()!="admin") throw runtime_error("Administrator access required."); return u->getId();
    }
    string studentsJson(const string& token) {
        lock_guard<mutex> lk(lockObj);
        adminOnly(token); auto rows=db.query("SELECT id,name,role FROM users WHERE role='student' ORDER BY name");
        string out="{\"ok\":true,\"students\":[";
        for(auto &r:rows){ if(out.back()!='[')out+=","; out+="{\"id\":\""+esc(r[0])+"\",\"name\":\""+esc(r[1])+"\",\"role\":\"student\"}"; }
        return out+"]}";
    }
    string resetPassword(const string& token,const string& id,const string& pw) {
        lock_guard<mutex> lk(lockObj);
        adminOnly(token); if(pw.size()<8) throw runtime_error("Password must contain at least 8 characters.");
        auto r=db.query("SELECT id FROM users WHERE id=? AND role='student'",{id}); if(r.empty()) throw runtime_error("Student account not found.");
        string salt=randomHex(8); db.query("UPDATE users SET salt=?,hash=? WHERE id=?",{salt,sha256(salt+pw),id});
        return "{\"ok\":true,\"message\":\"Student password updated.\"}";
    }
    string deleteStudent(const string& token,const string& id) {
        lock_guard<mutex> lk(lockObj);
        adminOnly(token); if(id=="admin.demo") throw runtime_error("Protected account cannot be deleted.");
        db.query("DELETE FROM cancellation_records WHERE user_id=?",{id});
        auto r=db.query("SELECT id FROM users WHERE id=? AND role='student'",{id}); if(r.empty()) throw runtime_error("Student account not found.");
        db.query("DELETE FROM users WHERE id=? AND role='student'",{id});
        for(auto it=sessions.begin();it!=sessions.end();) { if(it->second==id)it=sessions.erase(it); else ++it; }
        return "{\"ok\":true,\"message\":\"Student account deleted.\"}";
    }
    string menuJson(const string& token) {
        lock_guard<mutex> lk(lockObj);
        userFor(token); auto rows=db.query("SELECT day,meal,item FROM weekly_menu ORDER BY day,meal");
        string out="{\"ok\":true,\"menu\":["; for(auto&r:rows){if(out.back()!='[')out+=",";out+="{\"day\":"+r[0]+",\"meal\":"+r[1]+",\"item\":\""+esc(r[2])+"\"}";} return out+"]}";
    }
    string saveMenu(const string& token,int day,int meal,const string& item) {
        lock_guard<mutex> lk(lockObj);
        adminOnly(token); if(day<0||day>6||meal<0||meal>2)throw runtime_error("Invalid day or meal.");
        if(item.empty()||item.size()>180)throw runtime_error("Menu item must be 1 to 180 characters.");
        db.query("INSERT OR REPLACE INTO weekly_menu(day,meal,item) VALUES(?,?,?)",{to_string(day),to_string(meal),item});
        return "{\"ok\":true,\"message\":\"Weekly menu updated.\"}";
    }
    string activityJson(const string& token) {
        lock_guard<mutex> lk(lockObj);
        adminOnly(token); auto rows=db.query("SELECT c.user_id,u.name,c.meal_date,c.meal FROM cancellation_records c LEFT JOIN users u ON u.id=c.user_id ORDER BY c.meal_date DESC,c.meal");
        string out="{\"ok\":true,\"activity\":["; for(auto&r:rows){if(out.back()!='[')out+=",";out+="{\"id\":\""+esc(r[0])+"\",\"name\":\""+esc(r[1])+"\",\"date\":\""+esc(r[2])+"\",\"meal\":"+r[3]+",\"credit\":"+to_string(MEAL_CREDITS[stoi(r[3])])+"}";} return out+"]}";
    }
    string adminStats(const string& token) {
        lock_guard<mutex> lk(lockObj);
        adminOnly(token); auto a=db.query("SELECT COUNT(*) FROM users WHERE role='student'"); auto b=db.query("SELECT COUNT(*) FROM cancellation_records");
        auto c=db.query("SELECT COUNT(DISTINCT user_id) FROM cancellation_records"); auto rows=db.query("SELECT meal,COUNT(*) FROM cancellation_records GROUP BY meal");
        int credits=0;for(auto&r:rows)credits+=stoi(r[1])*MEAL_CREDITS[stoi(r[0])];
        return "{\"ok\":true,\"students\":"+a[0][0]+",\"cancellations\":"+b[0][0]+",\"activeStudents\":"+c[0][0]+",\"credits\":"+to_string(credits)+"}";
    }
    string changeOwnPassword(const string& token,const string& oldpw,const string& newpw) {
        lock_guard<mutex> lk(lockObj);
        auto u=userFor(token); if(newpw.size()<8)throw runtime_error("New password must contain at least 8 characters.");
        auto r=db.query("SELECT salt,hash FROM users WHERE id=?",{u->getId()}); if(r.empty()||sha256(r[0][0]+oldpw)!=r[0][1])throw runtime_error("Current password is incorrect.");
        string salt=randomHex(8);db.query("UPDATE users SET salt=?,hash=? WHERE id=?",{salt,sha256(salt+newpw),u->getId()});
        return "{\"ok\":true,\"message\":\"Password changed. Please sign in again.\"}";
    }

public:
    MessLink() : db(getenv("DB_PATH") ? getenv("DB_PATH") : "messlink.db") {
        db.query("CREATE TABLE IF NOT EXISTS users(id TEXT PRIMARY KEY, name TEXT, role TEXT, salt TEXT, hash TEXT)");
        db.query("CREATE TABLE IF NOT EXISTS cancellation_records(user_id TEXT, meal_date TEXT, meal INTEGER, "
                 "PRIMARY KEY(user_id,meal_date,meal))");
        db.query("CREATE TABLE IF NOT EXISTS weekly_menu(day INTEGER, meal INTEGER, item TEXT, PRIMARY KEY(day,meal))");
        db.query("CREATE TABLE IF NOT EXISTS app_settings(key TEXT PRIMARY KEY,value TEXT)");
        const char* defaults[7][3] = {
          {"Paratha, omelette & tea","Chicken pulao & raita","Daal, roti & salad"},
          {"Aloo paratha & yogurt","Daal chawal & salad","Chicken handi & roti"},
          {"Chana, naan & tea","Chicken karahi & roti","Mixed vegetables & roti"},
          {"Boiled egg & toast","Vegetable rice & raita","Aloo qeema & roti"},
          {"Halwa puri & chana","Chicken biryani & raita","Chicken pulao & raita"},
          {"Paratha & yogurt","Daal mash & roti","Chicken karahi & naan"},
          {"Omelette & toast","Pasta & garlic bread","Daal chawal & kachumber"}
        };
        if (db.query("SELECT day FROM weekly_menu LIMIT 1").empty())
          for(int d=0;d<7;d++) for(int m=0;m<3;m++) db.query("INSERT INTO weekly_menu(day,meal,item) VALUES(?,?,?)",{to_string(d),to_string(m),defaults[d][m]});
        if (db.query("SELECT id FROM users").empty()) {
            addUser("student.demo", "Demo Student", "student", "messmate123");
            addUser("staff.demo", "Demo Staff", "staff", "staff123");
        }
        // Ensure an admin account exists even when the database already has students.
        if (db.query("SELECT id FROM users WHERE id=?", {"admin.demo"}).empty()) {
            addUser("admin.demo", "Demo Admin", "admin", "admin123");
        }
    }

    string login(const string& id, const string& pw) {
        lock_guard<mutex> lk(lockObj);
        auto r = db.query("SELECT name,role,salt,hash FROM users WHERE id=?", {id});
        if (r.empty() || sha256(r[0][2] + pw) != r[0][3]) return "{\"ok\":false}";
        string token = randomHex(16);
        sessions[token] = id;
        return state(*makeUser(id, r[0][0], r[0][1]), token);
    }

    string createStudent(const string& token, const string& id, const string& name, const string& pw) {
        lock_guard<mutex> lk(lockObj);
        auto creator = userFor(token);
        if (creator->role() != "admin")
            throw runtime_error("Only an admin can create student accounts.");

        if (id.size() < 3 || id.size() > 30)
            throw runtime_error("Student ID must be 3 to 30 characters.");
        for (char c : id)
            if (!isalnum((unsigned char)c) && c != '.' && c != '_' && c != '-')
                throw runtime_error("Student ID can use letters, numbers, dot, underscore and hyphen only.");
        if (name.empty() || name.size() > 60)
            throw runtime_error("Please enter the student's name.");
        if (pw.size() < 8)
            throw runtime_error("Temporary password must be at least 8 characters.");
        if (!db.query("SELECT id FROM users WHERE id=?", {id}).empty())
            throw runtime_error("That student ID already exists.");

        addUser(id, name, "student", pw);
        return "{\"ok\":true,\"message\":\"Student account created.\",\"id\":\"" + esc(id) + "\"}";
    }

    string cancel(const string& token, const string& key) { return change(token, key, true); }
    string restore(const string& token, const string& key) { return change(token, key, false); }
};

string field(const string& body, const string& name) {
    size_t p = body.find("\"" + name + "\"");
    if (p == string::npos) return "";
    p = body.find(':', p);
    if (p == string::npos) return "";
    ++p;
    while (p < body.size() && isspace((unsigned char)body[p])) ++p;
    if (p >= body.size()) return "";
    if (body[p] != '"') {
        size_t e = body.find_first_of(",}", p);
        return body.substr(p, e == string::npos ? string::npos : e - p);
    }
    ++p;
    string out;
    bool escaped = false;
    for (; p < body.size(); ++p) {
        char c = body[p];
        if (escaped) {
            if (c == 'n') out += '\n';
            else if (c == 'r') out += '\r';
            else if (c == 't') out += '\t';
            else out += c;
            escaped = false;
        } else if (c == '\\') escaped = true;
        else if (c == '"') break;
        else out += c;
    }
    return out;
}

int main(int argc, char** argv) {
    if (argc > 1 && string(argv[1]) == "--test")
        { cout << sha256("abc") << "\n"; return 0; }
    MessLink mess;
    httplib::Server svr;
    svr.set_mount_point("/", "./public");
    auto run = [](httplib::Response& res, function<string()> fn) {
        try { res.set_content(fn(), "application/json"); }
        catch (const exception& e) { res.set_content(string("{\"error\":\"") + esc(e.what()) + "\"}", "application/json"); }
    };
    svr.Post("/api/login", [&](const httplib::Request& q, httplib::Response& r) {
        run(r, [&] { return mess.login(field(q.body, "id"), field(q.body, "password")); }); });
    // Self-registration is disabled: student accounts are created by an admin.
    svr.Post("/api/register", [&](const httplib::Request&, httplib::Response& r) {
        r.status = 403;
        r.set_content("{\"ok\":false,\"error\":\"Self-registration is disabled. Please contact the mess admin.\"}", "application/json");
    });
    svr.Post("/api/admin/create-student", [&](const httplib::Request& q, httplib::Response& r) {
        run(r, [&] {
            return mess.createStudent(field(q.body, "token"), field(q.body, "id"),
                                      field(q.body, "name"), field(q.body, "password"));
        });
    });
    svr.Post("/api/admin/students", [&](const httplib::Request& q, httplib::Response& r) { run(r,[&]{return mess.studentsJson(field(q.body,"token"));}); });
    svr.Post("/api/admin/reset-password", [&](const httplib::Request& q, httplib::Response& r) { run(r,[&]{return mess.resetPassword(field(q.body,"token"),field(q.body,"id"),field(q.body,"password"));}); });
    svr.Post("/api/admin/delete-student", [&](const httplib::Request& q, httplib::Response& r) { run(r,[&]{return mess.deleteStudent(field(q.body,"token"),field(q.body,"id"));}); });
    svr.Post("/api/admin/menu", [&](const httplib::Request& q, httplib::Response& r) { run(r,[&]{return mess.menuJson(field(q.body,"token"));}); });
    svr.Post("/api/admin/save-menu", [&](const httplib::Request& q, httplib::Response& r) { run(r,[&]{return mess.saveMenu(field(q.body,"token"),atoi(field(q.body,"day").c_str()),atoi(field(q.body,"meal").c_str()),field(q.body,"item"));}); });
    svr.Post("/api/admin/activity", [&](const httplib::Request& q, httplib::Response& r) { run(r,[&]{return mess.activityJson(field(q.body,"token"));}); });
    svr.Post("/api/admin/stats", [&](const httplib::Request& q, httplib::Response& r) { run(r,[&]{return mess.adminStats(field(q.body,"token"));}); });
    svr.Post("/api/password/change", [&](const httplib::Request& q, httplib::Response& r) { run(r,[&]{return mess.changeOwnPassword(field(q.body,"token"),field(q.body,"currentPassword"),field(q.body,"newPassword"));}); });
    svr.Post("/api/cancel", [&](const httplib::Request& q, httplib::Response& r) {
        run(r, [&] { return mess.cancel(field(q.body, "token"), field(q.body, "key")); }); });
    svr.Post("/api/restore", [&](const httplib::Request& q, httplib::Response& r) {
        run(r, [&] { return mess.restore(field(q.body, "token"), field(q.body, "key")); }); });
    const char* port = getenv("PORT");   // cloud hosts set PORT; locally we use 8080
    if (port) { cout << "MessLink online on port " << port << "\n"; svr.listen("0.0.0.0", atoi(port)); }
    else { cout << "MessLink is running. Open http://localhost:8080 in your browser.\n"; svr.listen("localhost", 8080); }
    return 0;
}
