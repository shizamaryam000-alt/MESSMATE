from pathlib import Path
import re, sys

ROOT = Path(__file__).resolve().parent
APP = ROOT / "public" / "app.js"
HTML = ROOT / "public" / "index.html"
CPP = ROOT / "main.cpp"

def read(p):
    if not p.exists():
        raise SystemExit(f"Missing file: {p}")
    return p.read_text(encoding="utf-8")

def replace_once(src, old, new, label):
    count = src.count(old)
    if count != 1:
        raise SystemExit(f"Stopped safely: expected exactly one match for {label}, found {count}. No files were changed.")
    return src.replace(old, new, 1)

app = read(APP)
html = read(HTML)
cpp = read(CPP)

# Frontend: calculate the Monday of the current local week.
app = replace_once(
    app,
    'const START=new Date(2026,11,14),REFUND=50,DAYS=',
    'const START=(()=>{let d=new Date();d.setHours(0,0,0,0);d.setDate(d.getDate()-((d.getDay()+6)%7));return d})(),REFUND=50,DAYS=',
    "dynamic week start"
)
app = replace_once(
    app,
    'let session=null,mode="login",toastTimer;const $=id=>document.getElementById(id),key=(d,m)=>d+"-"+m;',
    'let session=null,mode="login",toastTimer;const $=id=>document.getElementById(id),isoDay=d=>{let x=new Date(START);x.setDate(x.getDate()+d);return [x.getFullYear(),String(x.getMonth()+1).padStart(2,"0"),String(x.getDate()).padStart(2,"0")].join("-")},key=(d,m)=>isoDay(d)+"-"+m;',
    "date-based meal key"
)
app = replace_once(
    app,
    'function date(d){let x=new Date(START);x.setDate(x.getDate()+d);return x.toLocaleDateString("en-PK",{day:"numeric",month:"short"})}',
    'function date(d){let x=new Date(START);x.setDate(x.getDate()+d);return x.toLocaleDateString("en-PK",{day:"numeric",month:"short"})}\nfunction weekRange(){let a=new Date(START),b=new Date(START);b.setDate(b.getDate()+6);let fmt=x=>x.toLocaleDateString("en-PK",{day:"numeric",month:"short"}).toUpperCase();return fmt(a)+"–"+fmt(b)+" "+b.getFullYear()}\nfunction updateWeekLabels(){let s=weekRange();let a=$("weekLabel"),b=$("miniWeekCaption");if(a)a.textContent=s;if(b)b.textContent="Cancelled meal snapshot for "+s.toLowerCase()+".",null}',
    "dynamic week labels"
)
# Replace old hard-coded mini-week date numbers/month with calculated dates.
app = replace_once(
    app,
    'function renderMini(){let c=cancelled();$("miniWeek").innerHTML=DAYS.map((d,i)=>`<div class="mini-day ${new Date(START.getTime()+i*86400000).toDateString()===new Date().toDateString()?"today":""}"><b>${d.slice(0,3)}</b><strong>${14+i}</strong><small>Dec</small><div class="dots">${[0,1,2].map(m=>`<i class="${c.has(key(i,m))?"on":""}"></i>`).join("")}</div></div>`).join("")}',
    'function renderMini(){let c=cancelled();$("miniWeek").innerHTML=DAYS.map((d,i)=>{let x=new Date(START);x.setDate(x.getDate()+i);return `<div class="mini-day ${x.toDateString()===new Date().toDateString()?"today":""}"><b>${d.slice(0,3)}</b><strong>${x.getDate()}</strong><small>${x.toLocaleDateString("en-PK",{month:"short"})}</small><div class="dots">${[0,1,2].map(m=>`<i class="${c.has(key(i,m))?"on":""}"></i>`).join("")}</div></div>`}).join("")}',
    "dynamic mini calendar"
)
# Add labels update to render.
app = replace_once(
    app,
    'function rows(){let c=[...cancelled()].sort((a,b)=>{let [x,y]=a.split("-").map(Number),[u,v]=b.split("-").map(Number);return x-u||y-v});let make=(k,credit)=>{let[d,m]=k.split("-").map(Number);return `<div class="row"><span>${MEALS[m].n}</span><span>${DAYS[d]}, ${date(d)}</span><span>${credit?"Rs. "+REFUND:"Cancelled"}</span></div>`};$("creditRows").innerHTML=c.length?c.map(k=>make(k,true)).join(""):\'<div class="empty">No meal credits yet. Cancel an eligible meal to see it here.</div>\';$("historyRows").innerHTML=c.length?c.map(k=>make(k,false)).join(""):\'<div class="empty">No cancellations recorded for this menu week.</div>\'}',
    'function rows(){let c=[...cancelled()].sort();let make=(k,credit)=>{let p=k.split("-"),m=Number(p.pop()),ds=p.join("-"),x=new Date(ds+"T00:00:00"),d=Math.round((x-START)/86400000);return `<div class="row"><span>${MEALS[m].n}</span><span>${x.toLocaleDateString("en-PK",{weekday:"long",day:"numeric",month:"short"})}</span><span>${credit?"Rs. "+REFUND:"Cancelled"}</span></div>`};$("creditRows").innerHTML=c.length?c.map(k=>make(k,true)).join(""):\'<div class="empty">No meal credits yet. Cancel an eligible meal to see it here.</div>\';$("historyRows").innerHTML=c.length?c.map(k=>make(k,false)).join(""):\'<div class="empty">No cancellations recorded for this menu week.</div>\'}',
    "date-aware credit/history rows"
)

app = replace_once(app, 'function render(){if(!session)return;let c=cancelled(),n=c.size,first=', 'function render(){if(!session)return;updateWeekLabels();let c=cancelled(),n=c.size,first=', "refresh week labels")
# Replace frontend date-based lookups in next-meal loop (key helper now accepts day index).
# The key helper above converts day index to ISO date, so existing key(i,m) calls remain valid.

# HTML: make both date labels dynamic instead of hard-coded.
html = replace_once(html, 'Cancelled meal snapshot for 14–20 December 2026.', 'Cancelled meal snapshot for this week.', "overview week caption")
html = replace_once(html, '<label>WEEK 51 · 2026</label>', '<label id="weekNumber">CURRENT WEEK</label>', "overview week number")
html = replace_once(html, '<label>14–20 DEC 2026</label>', '<label id="weekLabel">CURRENT WEEK</label>', "menu week label")
html = replace_once(html, '<div class="section"><div><h2>Weekly overview</h2><p>Cancelled meal snapshot for this week.</p></div><label id="weekNumber">CURRENT WEEK</label></div>', '<div class="section"><div><h2>Weekly overview</h2><p id="miniWeekCaption">Cancelled meal snapshot for this week.</p></div><label id="weekNumber">CURRENT WEEK</label></div>', "overview caption id")

# Add ISO date + week number to dynamic label updater.
app = replace_once(
    app,
    'function updateWeekLabels(){let s=weekRange();let a=$("weekLabel"),b=$("miniWeekCaption");if(a)a.textContent=s;if(b)b.textContent="Cancelled meal snapshot for "+s.toLowerCase()+".",null}',
    'function updateWeekLabels(){let s=weekRange();let a=$("weekLabel"),b=$("miniWeekCaption"),w=$("weekNumber");if(a)a.textContent=s;if(b)b.textContent="Cancelled meal snapshot for "+s.toLowerCase()+".";if(w){let d=new Date(START);let jan1=new Date(d.getFullYear(),0,1);let n=Math.ceil((((d-jan1)/86400000)+jan1.getDay()+1)/7);w.textContent="WEEK "+n+" · "+d.getFullYear()}}',
    "week number label"
)

# Backend: store cancellations against actual calendar dates, not a reusable 0..6 index.
cpp = replace_once(
    cpp,
    'auto rows = db.query("SELECT day,meal FROM cancellations WHERE user_id=?", {u.getId()});',
    'auto rows = db.query("SELECT meal_date,meal FROM cancellation_records WHERE user_id=?", {u.getId()});',
    "backend cancellation state query"
)
cpp = replace_once(
    cpp,
    'static void parseKey(const string& key, int& day, int& meal) {\n        if (sscanf(key.c_str(), "%d-%d", &day, &meal) != 2 || day < 0 || day > 6 || meal < 0 || meal > 2)\n            throw invalid_argument("Invalid meal.");\n    }\n    static bool isClosed(int day, int meal) {   // week starts Monday 14 Dec 2026\n        tm t = {};\n        t.tm_year = 2026 - 1900; t.tm_mon = 11; t.tm_mday = 14 + day;\n        t.tm_hour = MEAL_HOURS[meal]; t.tm_isdst = -1;\n        return time(nullptr) > mktime(&t) - CUTOFF_HOURS * 3600;\n    }',
    'static void parseKey(const string& key, string& mealDate, int& meal) {\n        int y=0,mo=0,d=0;\n        if (sscanf(key.c_str(), "%4d-%2d-%2d-%d", &y, &mo, &d, &meal) != 4 || mo < 1 || mo > 12 || d < 1 || d > 31 || meal < 0 || meal > 2)\n            throw invalid_argument("Invalid meal date.");\n        tm t = {}; t.tm_year=y-1900; t.tm_mon=mo-1; t.tm_mday=d; t.tm_isdst=-1;\n        mktime(&t);\n        if (t.tm_year!=y-1900 || t.tm_mon!=mo-1 || t.tm_mday!=d) throw invalid_argument("Invalid meal date.");\n        char buf[11]; snprintf(buf,sizeof(buf),"%04d-%02d-%02d",y,mo,d); mealDate=buf;\n    }\n    static bool isClosed(const string& mealDate, int meal) {\n        int y=0,mo=0,d=0; sscanf(mealDate.c_str(), "%4d-%2d-%2d", &y, &mo, &d);\n        tm t = {}; t.tm_year=y-1900; t.tm_mon=mo-1; t.tm_mday=d;\n        t.tm_hour=MEAL_HOURS[meal]; t.tm_isdst=-1;\n        return time(nullptr) >= mktime(&t) - CUTOFF_HOURS * 3600;\n    }',
    "backend date parser and cutoff"
)
cpp = replace_once(
    cpp,
    'int d, m;\n        parseKey(key, d, m);\n        if (isClosed(d, m)) throw runtime_error("Too late: this meal closes 3 hours before it starts.");\n        vector<string> p = {u->getId(), to_string(d), to_string(m)};\n        db.query(cancel ? "INSERT OR IGNORE INTO cancellations(user_id,day,meal) VALUES(?,?,?)"\n                        : "DELETE FROM cancellations WHERE user_id=? AND day=? AND meal=?", p);',
    'string mealDate; int m;\n        parseKey(key, mealDate, m);\n        if (isClosed(mealDate, m)) throw runtime_error("Too late: this meal closes 3 hours before it starts.");\n        vector<string> p = {u->getId(), mealDate, to_string(m)};\n        db.query(cancel ? "INSERT OR IGNORE INTO cancellation_records(user_id,meal_date,meal) VALUES(?,?,?)"\n                        : "DELETE FROM cancellation_records WHERE user_id=? AND meal_date=? AND meal=?", p);',
    "backend cancellation write"
)
cpp = replace_once(
    cpp,
    'db.query("CREATE TABLE IF NOT EXISTS cancellations(user_id TEXT, day INTEGER, meal INTEGER, "\n                 "PRIMARY KEY(user_id,day,meal))");',
    'db.query("CREATE TABLE IF NOT EXISTS cancellation_records(user_id TEXT, meal_date TEXT, meal INTEGER, "\n                 "PRIMARY KEY(user_id,meal_date,meal))");',
    "date-keyed cancellation table"
)

# Back up each file, then write only after all expected source fragments matched.
for p in (APP, HTML, CPP):
    backup = p.with_suffix(p.suffix + ".before-dynamic-week")
    if not backup.exists():
        backup.write_text(p.read_text(encoding="utf-8"), encoding="utf-8")
APP.write_text(app, encoding="utf-8")
HTML.write_text(html, encoding="utf-8")
CPP.write_text(cpp, encoding="utf-8")
print("Updated app.js, index.html and main.cpp. Backups ending in .before-dynamic-week were created.")
print("Next: commit/push these three files to GitHub and wait for Railway to redeploy.")
