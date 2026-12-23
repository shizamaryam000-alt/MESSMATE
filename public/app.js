
const START=(()=>{let d=new Date();d.setHours(0,0,0,0);d.setDate(d.getDate()-((d.getDay()+6)%7));return d})(),
CREDITS=[167,200,301],
DAYS=["Monday","Tuesday","Wednesday","Thursday","Friday","Saturday","Sunday"],
MEALS=[
{n:"Breakfast",t:"7:00 AM",i:"☀",v:["Paratha · Omelette · Tea","Aloo paratha · Yogurt · Tea","Chana · Naan · Tea","Boiled egg · Toast · Tea","Halwa puri · Chana","Paratha · Yogurt · Tea","Omelette · Toast · Tea"]},
{n:"Lunch",t:"12:00 PM",i:"◒",v:["Chicken pulao · Raita","Daal chawal · Salad","Chicken karahi · Roti","Vegetable rice · Raita","Chicken biryani · Raita","Daal mash · Roti","Pasta · Garlic bread"]},
{n:"Dinner",t:"7:00 PM",i:"☾",v:["Daal · Roti · Salad","Chicken handi · Roti","Mixed vegetables · Roti","Aloo qeema · Roti","Chicken pulao · Raita","Karahi · Naan","Daal chawal · Kachumber"]}
];

let session=null,toastTimer;
const $=id=>document.getElementById(id);

const isoDay=d=>{
let x=new Date(START);
x.setDate(x.getDate()+d);
return [x.getFullYear(),String(x.getMonth()+1).padStart(2,"0"),String(x.getDate()).padStart(2,"0")].join("-");
};

const key=(d,m)=>isoDay(d)+"-"+m;

function closed(d,m){
let x=new Date(START);
x.setDate(x.getDate()+d);
x.setHours([7,12,19][m],0,0,0);
return Date.now()>=x.getTime()-10800000;
}

function date(d){
let x=new Date(START);
x.setDate(x.getDate()+d);
return x.toLocaleDateString("en-PK",{day:"numeric",month:"short"});
}

function weekRange(){
let a=new Date(START),b=new Date(START);
b.setDate(b.getDate()+6);
let fmt=x=>x.toLocaleDateString("en-PK",{day:"numeric",month:"short"}).toUpperCase();
return fmt(a)+"–"+fmt(b)+" "+b.getFullYear();
}

function updateWeekLabels(){
let s=weekRange();
let a=$("weekLabel"),b=$("miniWeekCaption"),w=$("weekNumber");
if(a)a.textContent=s;
if(b)b.textContent="Cancelled meal snapshot for "+s.toLowerCase()+".";
if(w){
let d=new Date(START);
let jan1=new Date(d.getFullYear(),0,1);
let n=Math.ceil((((d-jan1)/86400000)+jan1.getDay()+1)/7);
w.textContent="WEEK "+n+" · "+d.getFullYear();
}
}

function cancelled(){
return new Set(session.cancelled||[]);
}

function creditForMeal(keyValue){
let meal=Number(keyValue.split("-").pop());
return Number.isInteger(meal)&&meal>=0&&meal<3?CREDITS[meal]:0;
}

function creditTotal(){
return [...cancelled()].reduce((total,k)=>total+creditForMeal(k),0);
}

function toast(s,error=false){
let t=$("toast");
t.textContent=s;
t.className="toast show"+(error?" error":"");
clearTimeout(toastTimer);
toastTimer=setTimeout(()=>t.className="toast",2600);
}

async function api(path,data){
let r=await fetch("/api/"+path,{
method:"POST",
headers:{"Content-Type":"application/json"},
body:JSON.stringify(data)
});
let j=await r.json();
if(!r.ok||j.error||j.ok===false)throw Error(j.error||"Request failed");
return j;
}

function save(j){
session={
id:j.id,
name:j.name,
role:j.role,
token:j.token,
cancelled:j.cancelled||[]
};
localStorage.setItem("messmate26_session",JSON.stringify(session));
openApp();
}

// UPDATED LOGIN SCREEN SWITCHING
function openApp(){
$("auth").classList.add("hidden");
$("shell").classList.remove("hidden");

const isAdmin=session.role==="admin";

$("studentNav").classList.toggle("hidden",isAdmin);
$("navLabel").textContent=isAdmin?"ADMIN WORKSPACE":"STUDENT WORKSPACE";

$("sideName").textContent=session.name||session.id;
$("sideId").textContent=session.id;

let first=(session.name||session.id).split(" ")[0];
$("sideAvatar").textContent=first[0].toUpperCase();
$("topAvatar").textContent=first[0].toUpperCase();

// Reset every previously active screen
document.querySelectorAll(".view").forEach(v=>v.classList.remove("active"));
document.querySelectorAll(".nav").forEach(v=>v.classList.remove("active"));

$("sidebar").classList.remove("open");

if(isAdmin){
$("crumb").textContent="Admin dashboard";
$("view-admin").classList.add("active");
}else{
$("crumb").textContent="Overview";
$("view-overview").classList.add("active");

let overviewNav=document.querySelector('.nav[data-view="overview"]');
if(overviewNav)overviewNav.classList.add("active");

render();
}
}

function logout(){
session=null;
localStorage.removeItem("messmate26_session");

$("shell").classList.add("hidden");
$("auth").classList.remove("hidden");

$("password").value="";
$("studentId").value="";
$("authError").textContent="";

$("createStudentForm").reset();
$("adminSuccess").classList.add("hidden");
$("adminError").textContent="";
}

function render(){
if(!session||session.role!=="student")return;

updateWeekLabels();

let c=cancelled(),n=c.size;
let first=(session.name||session.id).split(" ")[0];

$("welcome").textContent="Welcome back, "+first+".";
$("sideName").textContent=session.name||session.id;
$("sideId").textContent=session.id;
$("sideAvatar").textContent=first[0].toUpperCase();
$("topAvatar").textContent=first[0].toUpperCase();

$("credit").textContent=$("creditLarge").textContent="Rs. "+creditTotal();
$("cancelled").textContent=$("historyCount").textContent=n+" meals";
$("remaining").textContent=21-n;
$("historyCredit").textContent="Rs. "+creditTotal();

renderMini();
renderMenu();
renderTables();
renderNext();
}

function renderMini(){
let c=cancelled();

$("miniWeek").innerHTML=DAYS.map((d,i)=>{
let x=new Date(START);
x.setDate(x.getDate()+i);

return `<div class="mini-day ${x.toDateString()===new Date().toDateString()?"today":""}">
<b>${d.slice(0,3)}</b>
<strong>${x.getDate()}</strong>
<small>${x.toLocaleDateString("en-PK",{month:"short"})}</small>
<div class="dots">${[0,1,2].map(m=>`<i class="${c.has(key(i,m))?"on":""}"></i>`).join("")}</div>
</div>`;
}).join("");
}

function renderMenu(){
let c=cancelled();

$("weeklyMenu").innerHTML=DAYS.map((d,i)=>`
<article class="daycard">
<div class="dayhead">
<b>${d}</b>
<small>${date(i)} · ${[0,1,2].filter(m=>c.has(key(i,m))).length}/3 cancelled</small>
</div>
${MEALS.map((meal,m)=>{
let k=key(i,m),off=closed(i,m),done=c.has(k);

return `<div class="meal">
<div class="mealicon">${meal.i}</div>
<div class="mealinfo">
<b>${meal.n}</b>
<small>${meal.t} · ${meal.v[i]}</small>
</div>
<div class="action">
${done
?`<button class="restore" data-action="restore" data-key="${k}" ${off?"disabled":""}>Restore</button>`
:off
?`<small>Closed</small>`
:`<button data-action="cancel" data-key="${k}">Cancel meal</button>`
}
</div>
</div>`;
}).join("")}
</article>`).join("");

$("weeklyMenu").querySelectorAll("button[data-action]").forEach(b=>{
b.onclick=()=>change(b.dataset.action,b.dataset.key);
});
}

function rows(){
let c=[...cancelled()].sort();

let make=(k,showCredit)=>{
let p=k.split("-"),m=Number(p.pop()),ds=p.join("-");
let x=new Date(ds+"T00:00:00");

return `<div class="row">
<span>${MEALS[m].n}</span>
<span>${x.toLocaleDateString("en-PK",{weekday:"long",day:"numeric",month:"short"})}</span>
<span>${showCredit?"Rs. "+creditForMeal(k):"Cancelled"}</span>
</div>`;
};

$("creditRows").innerHTML=c.length
?c.map(k=>make(k,true)).join("")
:'<div class="empty">No meal credits yet. Cancel an eligible meal to see it here.</div>';

$("historyRows").innerHTML=c.length
?c.map(k=>make(k,false)).join("")
:'<div class="empty">No cancellations recorded for this menu week.</div>';
}

function renderTables(){
rows();
}

function renderNext(){
let f=null,n=new Date();

for(let d=0;d<7&&!f;d++){
for(let m=0;m<3;m++){
let x=new Date(START);
x.setDate(x.getDate()+d);
x.setHours([7,12,19][m],0,0,0);

if(x>n){
f={d,m};
break;
}
}
}

if(!f){
$("nextTitle").textContent="This menu week is complete";
$("nextMeta").textContent="Check the next published menu when available.";
return;
}

let{d,m}=f;

$("nextTitle").textContent=MEALS[m].n+" · "+DAYS[d];
$("nextMeta").textContent=date(d)+" at "+MEALS[m].t+" — "+MEALS[m].v[d];

$("nextStatus").textContent=cancelled().has(key(d,m))
?"● You cancelled this meal"
:closed(d,m)
?"● Cancellation closed"
:"● Available to manage";
}

async function change(action,k){
let parts=k.split("-");
let d=Math.round((new Date(parts.slice(0,3).join("-")+"T00:00:00")-START)/86400000);
let m=Number(parts[3]);

if(closed(d,m)){
toast("The cancellation cutoff has passed.",true);
return;
}

try{
let j=await api(action,{token:session.token,key:k});
session.cancelled=j.cancelled||[];

localStorage.setItem("messmate26_session",JSON.stringify(session));

render();

toast(action==="cancel"
?"Meal cancelled. Rs. "+CREDITS[m]+" demo credit added."
:"Meal restored. Demo credit reversed.");

}catch(e){
if(/sign in|session/i.test(e.message))logout();
toast(e.message,true);
}
}

// LOGIN
$("authForm").onsubmit=async e=>{
e.preventDefault();
$("authError").textContent="";

let id=$("studentId").value.trim();
let password=$("password").value;

try{
let j=await api("login",{id,password});

if(!j.ok)throw Error("Incorrect student ID or password.");
if(!["student","admin"].includes(j.role))throw Error("This account role cannot access this portal.");

save(j);

}catch(err){
$("authError").textContent=err.message;
}
};

// ADMIN: CREATE STUDENT ACCOUNT
$("createStudentForm").onsubmit=async e=>{
e.preventDefault();

$("adminError").textContent="";
$("adminSuccess").classList.add("hidden");

let payload={
token:session?.token,
id:$("newStudentId").value.trim(),
name:$("newStudentName").value.trim(),
password:$("newStudentPassword").value
};

try{
let j=await api("admin/create-student",payload);

$("createStudentForm").reset();

$("adminSuccess").textContent=
"Student account created successfully for "+payload.id+". Give the student their ID and temporary password privately.";

$("adminSuccess").classList.remove("hidden");

toast(j.message||"Student account created.");

}catch(err){
$("adminError").textContent=err.message;
}
};

// STUDENT NAVIGATION
function nav(v){
if(session?.role!=="student")return;

document.querySelectorAll(".view").forEach(x=>
x.classList.toggle("active",x.id==="view-"+v)
);

document.querySelectorAll(".nav").forEach(x=>
x.classList.toggle("active",x.dataset.view===v)
);

$("crumb").textContent=({
overview:"Overview",
menu:"Weekly menu",
credits:"Meal credits",
history:"Meal history"
})[v];

$("sidebar").classList.remove("open");
scrollTo(0,0);
}

document.querySelectorAll(".nav").forEach(b=>{
b.onclick=()=>nav(b.dataset.view);
});

document.querySelectorAll("[data-goto]").forEach(b=>{
b.onclick=()=>nav(b.dataset.goto);
});

$("logout").onclick=$("topLogout").onclick=logout;

$("mobileMenu").onclick=()=>$("sidebar").classList.toggle("open");

// RESTORE SAVED LOGIN
try{
let s=JSON.parse(localStorage.getItem("messmate26_session")||"null");

if(s?.token&&s?.id&&s?.role){
session=s;
openApp();
}
}catch(e){
localStorage.removeItem("messmate26_session");
}
