
/* ==========================================
   MESSMATE26 - APPLICATION JAVASCRIPT
========================================== */

"use strict";

/* ==========================================
   CONFIGURATION
========================================== */

const CREDITS = [167, 200, 301];

const DAYS = [
  "Monday", "Tuesday", "Wednesday", "Thursday",
  "Friday", "Saturday", "Sunday"
];

const MEALS = [
  {
    n: "Breakfast",
    t: "7:00 AM",
    i: "☀",
    v: [
      "Paratha · Omelette · Tea",
      "Aloo paratha · Yogurt · Tea",
      "Chana · Naan · Tea",
      "Boiled egg · Toast · Tea",
      "Halwa puri · Chana",
      "Paratha · Yogurt · Tea",
      "Omelette · Toast · Tea"
    ]
  },
  {
    n: "Lunch",
    t: "12:00 PM",
    i: "◒",
    v: [
      "Chicken pulao · Raita",
      "Daal chawal · Salad",
      "Chicken karahi · Roti",
      "Vegetable rice · Raita",
      "Chicken biryani · Raita",
      "Daal mash · Roti",
      "Pasta · Garlic bread"
    ]
  },
  {
    n: "Dinner",
    t: "7:00 PM",
    i: "☾",
    v: [
      "Daal · Roti · Salad",
      "Chicken handi · Roti",
      "Mixed vegetables · Roti",
      "Aloo qeema · Roti",
      "Chicken pulao · Raita",
      "Karahi · Naan",
      "Daal chawal · Kachumber"
    ]
  }
];

/* ==========================================
   GLOBAL VARIABLES
========================================== */

let session = null;
let toastTimer = null;

const $ = id => document.getElementById(id);

const auth = $("auth");
const shell = $("shell");

/* ==========================================
   DATE FUNCTIONS
========================================== */

function getMonday() {
  const d = new Date();
  d.setHours(0, 0, 0, 0);
  d.setDate(d.getDate() - ((d.getDay() + 6) % 7));
  return d;
}

const START = getMonday();

function isoDay(day) {
  const d = new Date(START);
  d.setDate(d.getDate() + day);

  return [
    d.getFullYear(),
    String(d.getMonth() + 1).padStart(2, "0"),
    String(d.getDate()).padStart(2, "0")
  ].join("-");
}

function key(day, meal) {
  return isoDay(day) + "-" + meal;
}

function date(day) {
  const d = new Date(START);
  d.setDate(d.getDate() + day);

  return d.toLocaleDateString("en-PK", {
    day: "numeric",
    month: "short"
  });
}

function weekRange() {
  const a = new Date(START);
  const b = new Date(START);

  b.setDate(b.getDate() + 6);

  const fmt = d => d.toLocaleDateString("en-PK", {
    day: "numeric",
    month: "short"
  }).toUpperCase();

  return fmt(a) + " – " + fmt(b) + " " + b.getFullYear();
}

function closed(day, meal) {
  const d = new Date(START);
  d.setDate(d.getDate() + day);
  d.setHours([7, 12, 19][meal], 0, 0, 0);

  return Date.now() >= d.getTime() - 3 * 60 * 60 * 1000;
}

function updateWeekLabels() {
  const label = $("weekLabel");
  const menuLabel = $("menuWeekLabel");
  const caption = $("miniWeekCaption");
  const number = $("weekNumber");

  const range = weekRange();

  if (label) label.textContent = range;
  if (menuLabel) menuLabel.textContent = range;

  if (caption) {
    caption.textContent =
      "Cancelled meal snapshot for " + range.toLowerCase() + ".";
  }

  if (number) {
    const d = new Date(START);
    const jan1 = new Date(d.getFullYear(), 0, 1);

    const n = Math.ceil(
      (((d - jan1) / 86400000) + jan1.getDay() + 1) / 7
    );

    number.textContent = "WEEK " + n + " · " + d.getFullYear();
  }
}

/* ==========================================
   NOTIFICATIONS
========================================== */

function toast(message, error = false) {
  const t = $("toast");

  if (!t) return;

  t.textContent = message;
  t.className = "toast show" + (error ? " error" : "");

  clearTimeout(toastTimer);

  toastTimer = setTimeout(() => {
    t.className = "toast";
  }, 2800);
}

/* ==========================================
   API CONNECTION
========================================== */

async function api(path, data) {
  const response = await fetch("/api/" + path, {
    method: "POST",
    headers: {
      "Content-Type": "application/json"
    },
    body: JSON.stringify(data)
  });

  let result;

  try {
    result = await response.json();
  } catch {
    throw new Error("Server returned an invalid response.");
  }

  if (
    !response.ok ||
    result.error ||
    result.ok === false
  ) {
    throw new Error(
      result.error || result.message || "Request failed."
    );
  }

  return result;
}

/* ==========================================
   SESSION MANAGEMENT
========================================== */

function saveSession(data) {
  session = {
    id: data.id,
    name: data.name,
    role: data.role,
    token: data.token,
    cancelled: data.cancelled || []
  };

  localStorage.setItem(
    "messmate26_session",
    JSON.stringify(session)
  );

  openApp();
}

function clearSession() {
  session = null;

  localStorage.removeItem("messmate26_session");

  shell.classList.add("hidden");
  auth.classList.remove("hidden");

  $("password").value = "";
  $("studentId").value = "";
  $("authError").textContent = "";

  $("createStudentForm").reset();
  $("adminError").textContent = "";
  $("adminSuccess").textContent = "";
  $("adminSuccess").classList.add("hidden");
}

function logout() {
  clearSession();
  toast("You have been logged out.");
}

/* ==========================================
   USER INFORMATION
========================================== */

function updateUserDetails() {
  const name = session.name || session.id;
  const first = name.trim().split(/\s+/)[0] || "U";
  const initial = first.charAt(0).toUpperCase();

  $("sideName").textContent = name;
  $("sideId").textContent = session.id;

  $("sideAvatar").textContent = initial;
  $("topAvatar").textContent = initial;

  $("headerName").textContent = name;

  if ($("adminAccountId")) {
    $("adminAccountId").textContent = session.id;
  }
}

/* ==========================================
   OPEN APPLICATION
========================================== */

function openApp() {
  if (!session) return;

  auth.classList.add("hidden");
  shell.classList.remove("hidden");

  const isAdmin = session.role === "admin";

  $("studentNav").classList.toggle("hidden", isAdmin);
  $("adminNav").classList.toggle("hidden", !isAdmin);

  $("navLabel").textContent = isAdmin
    ? "ADMIN WORKSPACE"
    : "STUDENT WORKSPACE";

  updateUserDetails();

  document.querySelectorAll(".view").forEach(view => {
    view.classList.remove("active");
  });

  document.querySelectorAll(".nav").forEach(button => {
    button.classList.remove("active");
  });

  if (isAdmin) {
    showAdminView("admin");
  } else {
    showStudentView("overview");
    render();
  }
}

/* ==========================================
   STUDENT NAVIGATION
========================================== */

function showStudentView(viewName) {
  if (!session || session.role !== "student") return;

  document.querySelectorAll(".view").forEach(view => {
    view.classList.toggle(
      "active",
      view.id === "view-" + viewName
    );
  });

  document.querySelectorAll("#studentNav .nav").forEach(button => {
    button.classList.toggle(
      "active",
      button.dataset.view === viewName
    );
  });

  const titles = {
    overview: "Overview",
    menu: "Weekly Menu",
    credits: "Meal Credits",
    history: "Meal History"
  };

  $("crumb").textContent = titles[viewName] || "Dashboard";
  $("pageTitle").textContent = titles[viewName] || "Dashboard";

  $("sidebar").classList.remove("open");

  window.scrollTo(0, 0);
}

/* ==========================================
   ADMIN NAVIGATION
========================================== */

function showAdminView(viewName) {
  if (!session || session.role !== "admin") return;

  document.querySelectorAll(".view").forEach(view => {
    view.classList.toggle(
      "active",
      view.id === "view-" + viewName
    );
  });

  document.querySelectorAll("#adminNav .nav").forEach(button => {
    button.classList.toggle(
      "active",
      button.dataset.adminView === viewName
    );
  });

  const titles = {
    admin: "Admin Dashboard",
    "admin-students": "Create Student Account"
  };

  $("crumb").textContent = titles[viewName] || "Admin";
  $("pageTitle").textContent = titles[viewName] || "Admin";

  $("sidebar").classList.remove("open");

  window.scrollTo(0, 0);
}

/* ==========================================
   STUDENT DATA
========================================== */

function cancelled() {
  return new Set(session?.cancelled || []);
}

function creditForMeal(mealKey) {
  const meal = Number(mealKey.split("-").pop());

  if (
    Number.isInteger(meal) &&
    meal >= 0 &&
    meal < 3
  ) {
    return CREDITS[meal];
  }

  return 0;
}

function creditTotal() {
  return [...cancelled()].reduce(
    (total, item) => total + creditForMeal(item),
    0
  );
}

/* ==========================================
   STUDENT DASHBOARD RENDERING
========================================== */

function render() {
  if (!session || session.role !== "student") return;

  updateWeekLabels();

  const count = cancelled().size;
  const first = (session.name || session.id)
    .trim()
    .split(/\s+/)[0];

  $("welcome").textContent = "Welcome back, " + first + ".";

  $("credit").textContent = "Rs. " + creditTotal();
  $("creditLarge").textContent = "Rs. " + creditTotal();

  $("cancelled").textContent = count + " meals";
  $("historyCount").textContent = count + " meals";

  $("remaining").textContent = Math.max(0, 21 - count);

  $("historyCredit").textContent = "Rs. " + creditTotal();

  renderMini();
  renderMenu();
  renderRows();
  renderNext();
}

/* ==========================================
   MINI WEEK
========================================== */

function renderMini() {
  const c = cancelled();
  const today = new Date().toDateString();

  $("miniWeek").innerHTML = DAYS.map((day, i) => {
    const d = new Date(START);
    d.setDate(d.getDate() + i);

    const isToday = d.toDateString() === today;

    return `
      <div class="mini-day ${isToday ? "today" : ""}">
        <b>${day.slice(0, 3)}</b>
        <strong>${d.getDate()}</strong>
        <small>${d.toLocaleDateString("en-PK", {
          month: "short"
        })}</small>

        <div class="dots">
          ${[0, 1, 2].map(m => `
            <i class="${c.has(key(i, m)) ? "on" : ""}"></i>
          `).join("")}
        </div>
      </div>
    `;
  }).join("");
}

/* ==========================================
   WEEKLY MENU
========================================== */

function renderMenu() {
  const c = cancelled();

  $("weeklyMenu").innerHTML = DAYS.map((day, i) => `
    <article class="daycard">

      <div class="dayhead">
        <b>${day}</b>
        <small>
          ${date(i)} ·
          ${[0, 1, 2].filter(m => c.has(key(i, m))).length}/3 cancelled
        </small>
      </div>

      ${MEALS.map((meal, m) => {
        const mealKey = key(i, m);
        const isClosed = closed(i, m);
        const isCancelled = c.has(mealKey);

        return `
          <div class="meal">

            <div class="mealicon">${meal.i}</div>

            <div class="mealinfo">
              <b>${meal.n}</b>
              <small>${meal.t} · ${meal.v[i]}</small>
            </div>

            <div class="action">

              ${
                isCancelled
                  ? `
                    <button
                      class="restore"
                      data-action="restore"
                      data-key="${mealKey}"
                      ${isClosed ? "disabled" : ""}
                    >
                      Restore
                    </button>
                  `
                  : isClosed
                    ? `<small>Closed</small>`
                    : `
                      <button
                        data-action="cancel"
                        data-key="${mealKey}"
                      >
                        Cancel meal
                      </button>
                    `
              }

            </div>
          </div>
        `;
      }).join("")}

    </article>
  `).join("");

  $("weeklyMenu").querySelectorAll("button[data-action]").forEach(button => {
    button.addEventListener("click", () => {
      change(button.dataset.action, button.dataset.key);
    });
  });
}

/* ==========================================
   CREDIT AND HISTORY RECORDS
========================================== */

function renderRows() {
  const records = [...cancelled()].sort();

  const makeRow = (item, showCredit) => {
    const parts = item.split("-");
    const meal = Number(parts.pop());
    const dateString = parts.join("-");

    const d = new Date(dateString + "T00:00:00");

    return `
      <div class="row">
        <span>${MEALS[meal].n}</span>
        <span>
          ${d.toLocaleDateString("en-PK", {
            weekday: "long",
            day: "numeric",
            month: "short"
          })}
        </span>
        <span>
          ${showCredit
            ? "Rs. " + creditForMeal(item)
            : "Cancelled"}
        </span>
      </div>
    `;
  };

  $("creditRows").innerHTML = records.length
    ? records.map(item => makeRow(item, true)).join("")
    : '<div class="empty">No meal credits yet.</div>';

  $("historyRows").innerHTML = records.length
    ? records.map(item => makeRow(item, false)).join("")
    : '<div class="empty">No cancellations recorded for this menu week.</div>';
}

/* ==========================================
   NEXT UPCOMING MEAL
========================================== */

function renderNext() {
  let upcoming = null;
  const now = new Date();

  for (let day = 0; day < 7 && !upcoming; day++) {
    for (let meal = 0; meal < 3; meal++) {
      const d = new Date(START);

      d.setDate(d.getDate() + day);
      d.setHours([7, 12, 19][meal], 0, 0, 0);

      if (d > now) {
        upcoming = { day, meal };
        break;
      }
    }
  }

  if (!upcoming) {
    $("nextTitle").textContent = "This menu week is complete";
    $("nextMeta").textContent =
      "Check the next published menu when available.";
    $("nextStatus").textContent = "";
    return;
  }

  const { day, meal } = upcoming;
  const mealKey = key(day, meal);

  $("nextTitle").textContent =
    MEALS[meal].n + " · " + DAYS[day];

  $("nextMeta").textContent =
    date(day) + " at " + MEALS[meal].t +
    " — " + MEALS[meal].v[day];

  $("nextStatus").textContent =
    cancelled().has(mealKey)
      ? "You cancelled this meal."
      : closed(day, meal)
        ? "Cancellation closed."
        : "Available to manage.";
}

/* ==========================================
   CANCEL OR RESTORE MEAL
========================================== */

async function change(action, mealKey) {
  const parts = mealKey.split("-");
  const meal = Number(parts.pop());

  const selectedDate = new Date(
    parts.join("-") + "T00:00:00"
  );

  const day = Math.round(
    (selectedDate - START) / 86400000
  );

  if (day < 0 || day > 6 || meal < 0 || meal > 2) {
    toast("Invalid meal selection.", true);
    return;
  }

  if (closed(day, meal)) {
    toast("The cancellation cutoff has passed.", true);
    return;
  }

  try {
    const result = await api(action, {
      token: session.token,
      key: mealKey
    });

    session.cancelled = result.cancelled || [];

    localStorage.setItem(
      "messmate26_session",
      JSON.stringify(session)
    );

    render();

    toast(
      action === "cancel"
        ? "Meal cancelled. Rs. " + CREDITS[meal] + " credit added."
        : "Meal restored. Credit reversed."
    );

  } catch (error) {
    if (/sign in|session|token/i.test(error.message)) {
      logout();
    }

    toast(error.message, true);
  }
}

/* ==========================================
   LOGIN
========================================== */

$("authForm").addEventListener("submit", async event => {
  event.preventDefault();

  $("authError").textContent = "";

  const id = $("studentId").value.trim();
  const password = $("password").value;

  try {
    const result = await api("login", {
      id,
      password
    });

    if (!result.ok) {
      throw new Error("Incorrect ID or password.");
    }

    if (!["student", "admin"].includes(result.role)) {
      throw new Error("This account cannot access the portal.");
    }

    if (!result.token) {
      throw new Error("Server did not return a login token.");
    }

    saveSession(result);

  } catch (error) {
    $("authError").textContent = error.message;
  }
});

/* ==========================================
   ADMIN - CREATE STUDENT ACCOUNT
========================================== */

$("createStudentForm").addEventListener("submit", async event => {
  event.preventDefault();

  if (!session || session.role !== "admin") {
    toast("Administrator access required.", true);
    return;
  }

  $("adminError").textContent = "";
  $("adminSuccess").textContent = "";
  $("adminSuccess").classList.add("hidden");

  const payload = {
    token: session.token,
    id: $("newStudentId").value.trim(),
    name: $("newStudentName").value.trim(),
    password: $("newStudentPassword").value
  };

  try {
    const result = await api("admin/create-student", payload);

    $("createStudentForm").reset();

    $("adminSuccess").textContent =
      result.message || "Student account created successfully.";

    $("adminSuccess").classList.remove("hidden");

    toast("Student account created successfully.");

  } catch (error) {
    $("adminError").textContent = error.message;
  }
});

/* ==========================================
   NAVIGATION EVENTS
========================================== */

document.querySelectorAll("#studentNav [data-view]").forEach(button => {
  button.addEventListener("click", () => {
    showStudentView(button.dataset.view);
  });
});

document.querySelectorAll("#adminNav [data-admin-view]").forEach(button => {
  button.addEventListener("click", () => {
    showAdminView(button.dataset.adminView);
  });
});

document.querySelectorAll("[data-goto]").forEach(button => {
  button.addEventListener("click", () => {
    showStudentView(button.dataset.goto);
  });
});

document.querySelectorAll("[data-admin-goto]").forEach(button => {
  button.addEventListener("click", () => {
    showAdminView(button.dataset.adminGoto);
  });
});

/* ==========================================
   LOGOUT BUTTONS
========================================== */

$("logout").addEventListener("click", logout);
$("topLogout").addEventListener("click", logout);

/* ==========================================
   RESTORE SAVED SESSION
========================================== */

try {
  const saved = JSON.parse(
    localStorage.getItem("messmate26_session") || "null"
  );

  if (
    saved &&
    saved.token &&
    saved.id &&
    ["student", "admin"].includes(saved.role)
  ) {
    session = {
      id: saved.id,
      name: saved.name || saved.id,
      role: saved.role,
      token: saved.token,
      cancelled: saved.cancelled || []
    };

    openApp();
  }

} catch (error) {
  localStorage.removeItem("messmate26_session");
}
