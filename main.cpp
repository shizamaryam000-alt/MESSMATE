
// MESSMATE26: C++ server + SQLite + role-based accounts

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
#include <string>
#include <cctype>

using namespace std;

const int MEAL_CREDITS[3] = {167, 200, 301};
const int CUTOFF_HOURS = 3;
const int MEAL_HOURS[3] = {7, 12, 19};

const string MEAL_NAMES[3] = {
    "Breakfast", "Lunch", "Dinner"
};

// ---------- SHA-256 ----------

string sha256(const string& msg) {
    static const uint32_t k[64] = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
    };

    uint32_t h[8] = {
        0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
        0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19
    };

    string d = msg;
    d += (char)0x80;

    while (d.size() % 64 != 56) d += (char)0;

    uint64_t bits = (uint64_t)msg.size() * 8;

    for (int i = 7; i >= 0; i--)
        d += (char)((bits >> (i * 8)) & 0xff);

    auto rotr = [](uint32_t x, int n) {
        return (x >> n) | (x << (32 - n));
    };

    for (size_t off = 0; off < d.size(); off += 64) {
        uint32_t w[64];

        for (int i = 0; i < 16; i++) {
            w[i] =
                ((uint8_t)d[off+i*4] << 24) |
                ((uint8_t)d[off+i*4+1] << 16) |
                ((uint8_t)d[off+i*4+2] << 8) |
                (uint8_t)d[off+i*4+3];
        }

        for (int i = 16; i < 64; i++) {
            uint32_t s0 =
                rotr(w[i-15],7) ^
                rotr(w[i-15],18) ^
                (w[i-15] >> 3);

            uint32_t s1 =
                rotr(w[i-2],17) ^
                rotr(w[i-2],19) ^
                (w[i-2] >> 10);

            w[i] = w[i-16] + s0 + w[i-7] + s1;
        }

        uint32_t a=h[0], b=h[1], c=h[2], dd=h[3];
        uint32_t e=h[4], f=h[5], g=h[6], hh=h[7];

        for (int i = 0; i < 64; i++) {
            uint32_t t1 =
                hh +
                (rotr(e,6)^rotr(e,11)^rotr(e,25)) +
                ((e&f)^(~e&g)) +
                k[i] + w[i];

            uint32_t t2 =
                (rotr(a,2)^rotr(a,13)^rotr(a,22)) +
                ((a&b)^(a&c)^(b&c));

            hh=g; g=f; f=e; e=dd+t1;
            dd=c; c=b; b=a; a=t1+t2;
        }

        h[0]+=a; h[1]+=b; h[2]+=c; h[3]+=dd;
        h[4]+=e; h[5]+=f; h[6]+=g; h[7]+=hh;
    }

    char out[65];

    for (int i = 0; i < 8; i++)
        snprintf(out + i * 8, 9, "%08x", h[i]);

    return string(out);
}

// ---------- UTILITIES ----------

string randomHex(int bytes) {
    static mt19937_64 gen{random_device{}()};
    string s;
    char buf[3];

    for (int i = 0; i < bytes; i++) {
        snprintf(buf, 3, "%02x", (unsigned)(gen() & 0xff));
        s += buf;
    }

    return s;
}

string esc(const string& s) {
    string o;

    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        if (c >= 32) o += c;
    }

    return o;
}

// ---------- DATABASE ----------

class Database {
    sqlite3* db = nullptr;

public:
    Database(const string& path) {
        if (sqlite3_open(path.c_str(), &db))
            throw runtime_error("Cannot open database.");
    }

    ~Database() {
        sqlite3_close(db);
    }

    vector<vector<string>> query(
        const string& sql,
        const vector<string>& params = {}
    ) {
        sqlite3_stmt* st = nullptr;

        if (sqlite3_prepare_v2(db, sql.c_str(), -1, &st, nullptr)
            != SQLITE_OK) {
            throw runtime_error(sqlite3_errmsg(db));
        }

        for (size_t i = 0; i < params.size(); i++) {
            sqlite3_bind_text(
                st, (int)i + 1,
                params[i].c_str(), -1, SQLITE_TRANSIENT
            );
        }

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

        if (rc != SQLITE_DONE)
            throw runtime_error(sqlite3_errmsg(db));

        return rows;
    }
};

// ---------- USER CLASSES ----------

class User {
protected:
    string id, name;

public:
    User(string i, string n) : id(i), name(n) {}

    virtual string role() const = 0;

    string getId() const { return id; }
    string getName() const { return name; }

    virtual ~User() {}
};

class Student : public User {
public:
    using User::User;
    string role() const override { return "student"; }
};

class Staff : public User {
public:
    using User::User;
    string role() const override { return "staff"; }
};

class Admin : public User {
public:
    using User::User;
    string role() const override { return "admin"; }
};

unique_ptr<User> makeUser(
    const string& id,
    const string& name,
    const string& role
) {
    if (role == "admin")
        return make_unique<Admin>(id, name);

    if (role == "staff")
        return make_unique<Staff>(id, name);

    return make_unique<Student>(id, name);
}

// ---------- MESSMATE MANAGER ----------

class MessLink {
    Database db;

    map<string, string> sessions;
    mutex lockObj;

    // Create account with salted password hash.
    void addUser(
        const string& id,
        const string& name,
        const string& role,
        const string& pw
    ) {
        string salt = randomHex(8);

        db.query(
            "INSERT INTO users(id,name,role,salt,hash) VALUES(?,?,?,?,?)",
            {id, name, role, salt, sha256(salt + pw)}
        );
    }

    // Get user from login token.
    unique_ptr<User> userFor(const string& token) {
        auto it = sessions.find(token);

        if (it == sessions.end())
            throw runtime_error("Please sign in again.");

        auto r = db.query(
            "SELECT id,name,role FROM users WHERE id=?",
            {it->second}
        );

        if (r.empty())
            throw runtime_error("Please sign in again.");

        return makeUser(r[0][0], r[0][1], r[0][2]);
    }

    // Check admin permission.
    unique_ptr<User> adminFor(const string& token) {
        auto u = userFor(token);

        if (u->role() != "admin")
            throw runtime_error("Admin access required.");

        return u;
    }

    // Generate student state.
    string state(const User& u, const string& token) {
        auto rows = db.query(
            "SELECT meal_date,meal FROM cancellation_records WHERE user_id=?",
            {u.getId()}
        );

        string keys;
        int totalRefund = 0;

        for (auto& r : rows) {
            keys += (keys.empty() ? "" : ",") +
                string("\"") + esc(r[0]) + "-" + esc(r[1]) + "\"";

            int meal = stoi(r[1]);

            if (meal >= 0 && meal < 3)
                totalRefund += MEAL_CREDITS[meal];
        }

        return
            "{\"ok\":true,"
            "\"token\":\"" + esc(token) + "\","
            "\"id\":\"" + esc(u.getId()) + "\","
            "\"name\":\"" + esc(u.getName()) + "\","
            "\"role\":\"" + u.role() + "\","
            "\"refund\":" + to_string(totalRefund) + ","
            "\"cancelled\":[" + keys + "]}";
    }

    static void parseKey(
        const string& key,
        string& mealDate,
        int& meal
    ) {
        int y=0, mo=0, d=0;

        if (sscanf(key.c_str(), "%4d-%2d-%2d-%d",
            &y, &mo, &d, &meal) != 4 ||
            mo < 1 || mo > 12 ||
            d < 1 || d > 31 ||
            meal < 0 || meal > 2) {
            throw invalid_argument("Invalid meal date.");
        }

        tm t = {};
        t.tm_year = y - 1900;
        t.tm_mon = mo - 1;
        t.tm_mday = d;
        t.tm_isdst = -1;

        mktime(&t);

        if (t.tm_year != y-1900 ||
            t.tm_mon != mo-1 ||
            t.tm_mday != d) {
            throw invalid_argument("Invalid meal date.");
        }

        char buf[11];
        snprintf(buf, sizeof(buf), "%04d-%02d-%02d", y, mo, d);
        mealDate = buf;
    }

    static bool isClosed(const string& mealDate, int meal) {
        int y=0, mo=0, d=0;

        sscanf(mealDate.c_str(), "%4d-%2d-%2d", &y, &mo, &d);

        tm t = {};
        t.tm_year = y - 1900;
        t.tm_mon = mo - 1;
        t.tm_mday = d;
        t.tm_hour = MEAL_HOURS[meal];
        t.tm_isdst = -1;

        return time(nullptr) >=
            mktime(&t) - CUTOFF_HOURS * 3600;
    }

    // Cancel or restore meal.
    string change(
        const string& token,
        const string& key,
        bool cancel
    ) {
        lock_guard<mutex> lk(lockObj);

        auto u = userFor(token);

        if (u->role() != "student")
            throw runtime_error("Only students can change meals.");

        string mealDate;
        int m;

        parseKey(key, mealDate, m);

        if (isClosed(mealDate, m))
            throw runtime_error(
                "Too late: this meal closes 3 hours before it starts."
            );

        vector<string> p = {
            u->getId(),
            mealDate,
            to_string(m)
        };

        db.query(
            cancel
            ? "INSERT OR IGNORE INTO cancellation_records(user_id,meal_date,meal) VALUES(?,?,?)"
            : "DELETE FROM cancellation_records WHERE user_id=? AND meal_date=? AND meal=?",
            p
        );

        return state(*u, token);
    }

public:

    MessLink()
        : db(getenv("DB_PATH") ? getenv("DB_PATH") : "messlink.db") {

        db.query(
            "CREATE TABLE IF NOT EXISTS users("
            "id TEXT PRIMARY KEY,"
            "name TEXT,"
            "role TEXT,"
            "salt TEXT,"
            "hash TEXT)"
        );

        db.query(
            "CREATE TABLE IF NOT EXISTS cancellation_records("
            "user_id TEXT,"
            "meal_date TEXT,"
            "meal INTEGER,"
            "PRIMARY KEY(user_id,meal_date,meal))"
        );

        if (db.query("SELECT id FROM users").empty()) {
            addUser(
                "student.demo",
                "Demo Student",
                "student",
                "messmate123"
            );

            addUser(
                "staff.demo",
                "Demo Staff",
                "staff",
                "staff123"
            );
        }

        // Ensure admin account exists.
        if (db.query(
            "SELECT id FROM users WHERE id=?",
            {"admin.demo"}
        ).empty()) {
            addUser(
                "admin.demo",
                "Demo Admin",
                "admin",
                "admin123"
            );
        }
    }

    // ---------- LOGIN ----------

    string login(const string& id, const string& pw) {
        lock_guard<mutex> lk(lockObj);

        auto r = db.query(
            "SELECT name,role,salt,hash FROM users WHERE id=?",
            {id}
        );

        if (r.empty() || sha256(r[0][2] + pw) != r[0][3])
            return "{\"ok\":false}";

        string token = randomHex(16);
        sessions[token] = id;

        return state(
            *makeUser(id, r[0][0], r[0][1]),
            token
        );
    }

    // ---------- ADMIN: CREATE STUDENT ----------

    string createStudent(
        const string& token,
        const string& id,
        const string& name,
        const string& pw
    ) {
        lock_guard<mutex> lk(lockObj);

        adminFor(token);

        if (id.size() < 3 || id.size() > 30)
            throw runtime_error("Student ID must be 3 to 30 characters.");

        for (char c : id) {
            if (!isalnum((unsigned char)c) &&
                c != '.' && c != '_' && c != '-') {
                throw runtime_error("Invalid student ID.");
            }
        }

        if (name.empty() || name.size() > 60)
            throw runtime_error("Please enter the student's name.");

        if (pw.size() < 8)
            throw runtime_error("Password must be at least 8 characters.");

        if (!db.query(
            "SELECT id FROM users WHERE id=?",
            {id}
        ).empty()) {
            throw runtime_error("That student ID already exists.");
        }

        addUser(id, name, "student", pw);

        return
            "{\"ok\":true,"
            "\"message\":\"Student account created.\","
            "\"id\":\"" + esc(id) + "\"}";
    }

    // ---------- ADMIN: VIEW STUDENTS ----------

    string getStudents(const string& token) {
        lock_guard<mutex> lk(lockObj);

        adminFor(token);

        auto rows = db.query(
            "SELECT u.id,u.name,"
            "COALESCE(SUM(CASE c.meal "
            "WHEN 0 THEN 167 WHEN 1 THEN 200 "
            "WHEN 2 THEN 301 ELSE 0 END),0) "
            "FROM users u "
            "LEFT JOIN cancellation_records c ON u.id=c.user_id "
            "WHERE u.role='student' "
            "GROUP BY u.id,u.name "
            "ORDER BY u.name"
        );

        string result = "{\"ok\":true,\"students\":[";
        bool first = true;

        for (auto& r : rows) {
            if (!first) result += ",";
            first = false;

            result +=
                "{\"id\":\"" + esc(r[0]) + "\","
                "\"name\":\"" + esc(r[1]) + "\","
                "\"refund\":" + r[2] + "}";
        }

        result += "]}";

        return result;
    }

    // ---------- ADMIN: DELETE STUDENT ----------

    string deleteStudent(
        const string& token,
        const string& studentId
    ) {
        lock_guard<mutex> lk(lockObj);

        adminFor(token);

        if (studentId.empty())
            throw runtime_error("Student ID is required.");

        auto student = db.query(
            "SELECT id FROM users WHERE id=? AND role='student'",
            {studentId}
        );

        if (student.empty())
            throw runtime_error("Student account not found.");

        db.query(
            "DELETE FROM cancellation_records WHERE user_id=?",
            {studentId}
        );

        db.query(
            "DELETE FROM users WHERE id=? AND role='student'",
            {studentId}
        );

        // Invalidate sessions belonging to deleted student.
        for (auto it = sessions.begin(); it != sessions.end();) {
            if (it->second == studentId)
                it = sessions.erase(it);
            else
                ++it;
        }

        return
            "{\"ok\":true,"
            "\"message\":\"Student account deleted.\"}";
    }

    // ---------- ADMIN: RESET STUDENT PASSWORD ----------

    string resetStudentPassword(
        const string& token,
        const string& studentId,
        const string& newPassword
    ) {
        lock_guard<mutex> lk(lockObj);

        adminFor(token);

        if (newPassword.size() < 8)
            throw runtime_error("Password must be at least 8 characters.");

        auto student = db.query(
            "SELECT id FROM users WHERE id=? AND role='student'",
            {studentId}
        );

        if (student.empty())
            throw runtime_error("Student account not found.");

        string salt = randomHex(8);
        string hashed = sha256(salt + newPassword);

        db.query(
            "UPDATE users SET salt=?,hash=? WHERE id=? AND role='student'",
            {salt, hashed, studentId}
        );

        // Invalidate all existing sessions for this student.
        for (auto it = sessions.begin(); it != sessions.end();) {
            if (it->second == studentId)
                it = sessions.erase(it);
            else
                ++it;
        }

        return
            "{\"ok\":true,"
            "\"message\":\"Student password reset successfully.\"}";
    }

    // ---------- ADMIN: DASHBOARD STATISTICS ----------

    string getAdminStats(const string& token) {
        lock_guard<mutex> lk(lockObj);

        adminFor(token);

        auto students = db.query(
            "SELECT COUNT(*) FROM users WHERE role='student'"
        );

        auto cancellations = db.query(
            "SELECT COUNT(*) FROM cancellation_records"
        );

        auto refunds = db.query(
            "SELECT COALESCE(SUM(CASE meal "
            "WHEN 0 THEN 167 WHEN 1 THEN 200 "
            "WHEN 2 THEN 301 ELSE 0 END),0) "
            "FROM cancellation_records"
        );

        return
            "{\"ok\":true,"
            "\"totalStudents\":" + students[0][0] + ","
            "\"cancelledMeals\":" + cancellations[0][0] + ","
            "\"totalRefund\":" + refunds[0][0] + "}";
    }

    // ---------- ADMIN: MEAL ACTIVITY ----------

    string getMealActivity(const string& token) {
        lock_guard<mutex> lk(lockObj);

        adminFor(token);

        auto rows = db.query(
            "SELECT u.id,u.name,c.meal_date,c.meal "
            "FROM cancellation_records c "
            "JOIN users u ON u.id=c.user_id "
            "WHERE u.role='student' "
            "ORDER BY c.meal_date DESC,c.meal"
        );

        string result = "{\"ok\":true,\"activities\":[";
        bool first = true;

        for (auto& r : rows) {
            if (!first) result += ",";
            first = false;

            int meal = stoi(r[3]);
            int refund = (meal >= 0 && meal < 3)
                ? MEAL_CREDITS[meal] : 0;

            string mealName = (meal >= 0 && meal < 3)
                ? MEAL_NAMES[meal] : "Unknown";

            result +=
                "{\"studentId\":\"" + esc(r[0]) + "\","
                "\"name\":\"" + esc(r[1]) + "\","
                "\"date\":\"" + esc(r[2]) + "\","
                "\"meal\":\"" + mealName + "\","
                "\"refund\":" + to_string(refund) + "}";
        }

        result += "]}";

        return result;
    }

    // ---------- STUDENT MEAL FEATURES ----------

    string cancel(const string& token, const string& key) {
        return change(token, key, true);
    }

    string restore(const string& token, const string& key) {
        return change(token, key, false);
    }
};

// ---------- JSON FIELD READER ----------

string field(const string& body, const string& name) {
    size_t p = body.find("\"" + name + "\"");

    if (p == string::npos) return "";

    p = body.find(':', p);
    if (p == string::npos) return "";

    p = body.find('"', p);
    if (p == string::npos) return "";

    size_t e = body.find('"', p + 1);

    return e == string::npos
        ? ""
        : body.substr(p + 1, e - p - 1);
}

// ---------- MAIN SERVER ----------

int main(int argc, char** argv) {
    if (argc > 1 && string(argv[1]) == "--test") {
        cout << sha256("abc") << "\n";
        return 0;
    }

    MessLink mess;
    httplib::Server svr;

    svr.set_mount_point("/", "./public");

    auto run = [](
        httplib::Response& res,
        function<string()> fn
    ) {
        try {
            res.set_content(fn(), "application/json");
        }
        catch (const exception& e) {
            res.set_content(
                string("{\"ok\":false,\"error\":\"") +
                esc(e.what()) + "\"}",
                "application/json"
            );
        }
    };

    // ---------- LOGIN ----------

    svr.Post("/api/login", [&](const httplib::Request& q,
                               httplib::Response& r) {
        run(r, [&] {
            return mess.login(
                field(q.body, "id"),
                field(q.body, "password")
            );
        });
    });

    // Public registration disabled.
    svr.Post("/api/register", [&](const httplib::Request&,
                                  httplib::Response& r) {
        r.status = 403;

        r.set_content(
            "{\"ok\":false,"
            "\"error\":\"Self-registration is disabled. Please contact the mess admin.\"}",
            "application/json"
        );
    });

    // ---------- ADMIN ROUTES ----------

    svr.Post("/api/admin/create-student",
        [&](const httplib::Request& q, httplib::Response& r) {
            run(r, [&] {
                return mess.createStudent(
                    field(q.body, "token"),
                    field(q.body, "id"),
                    field(q.body, "name"),
                    field(q.body, "password")
                );
            });
        }
    );

    svr.Post("/api/admin/students",
        [&](const httplib::Request& q, httplib::Response& r) {
            run(r, [&] {
                return mess.getStudents(
                    field(q.body, "token")
                );
            });
        }
    );

    svr.Post("/api/admin/delete-student",
        [&](const httplib::Request& q, httplib::Response& r) {
            run(r, [&] {
                return mess.deleteStudent(
                    field(q.body, "token"),
                    field(q.body, "id")
                );
            });
        }
    );

    svr.Post("/api/admin/reset-password",
        [&](const httplib::Request& q, httplib::Response& r) {
            run(r, [&] {
                return mess.resetStudentPassword(
                    field(q.body, "token"),
                    field(q.body, "id"),
                    field(q.body, "password")
                );
            });
        }
    );

    svr.Post("/api/admin/stats",
        [&](const httplib::Request& q, httplib::Response& r) {
            run(r, [&] {
                return mess.getAdminStats(
                    field(q.body, "token")
                );
            });
        }
    );

    svr.Post("/api/admin/meal-activity",
        [&](const httplib::Request& q, httplib::Response& r) {
            run(r, [&] {
                return mess.getMealActivity(
                    field(q.body, "token")
                );
            });
        }
    );

    // ---------- STUDENT ROUTES ----------

    svr.Post("/api/cancel",
        [&](const httplib::Request& q, httplib::Response& r) {
            run(r, [&] {
                return mess.cancel(
                    field(q.body, "token"),
                    field(q.body, "key")
                );
            });
        }
    );

    svr.Post("/api/restore",
        [&](const httplib::Request& q, httplib::Response& r) {
            run(r, [&] {
                return mess.restore(
                    field(q.body, "token"),
                    field(q.body, "key")
                );
            });
        }
    );

    // ---------- START SERVER ----------

    const char* port = getenv("PORT");

    if (port) {
        cout << "MESSMATE26 online on port " << port << "\n";
        svr.listen("0.0.0.0", atoi(port));
    }
    else {
        cout << "MESSMATE26 running at http://localhost:8080\n";
        svr.listen("localhost", 8080);
    }

    return 0;
}
