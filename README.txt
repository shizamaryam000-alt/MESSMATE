MESSLINK - STAGE 1 (C++ server + SQLite database + accounts)
=============================================================
main.cpp    C++ server: User/Student/Staff/Admin classes, SQLite database,
            hashed passwords (SHA-256 + salt), login sessions, exceptions.
sqlite3.c / sqlite3.h   SQLite database engine (public domain).
httplib.h   HTTP library (MIT).   public/index.html   the website.

BUILD (Windows, VS Code terminal, inside this folder). Do step 1 once.
  1) gcc -c sqlite3.c -o sqlite3.o
  2) g++ -std=c++17 main.cpp sqlite3.o -o MessLink.exe -lws2_32 -lwsock32
Linux/Mac:  gcc -c sqlite3.c -o sqlite3.o
            g++ -std=c++17 main.cpp sqlite3.o -o messlink -pthread -ldl

RUN   .\MessLink.exe   then open http://localhost:8080
Accounts: student.demo/messmate123  staff.demo/staff123  admin.demo/admin123
Students can also create their own account on the login screen.
Data is stored in messlink.db (created automatically).
Refund (Rs. 50) and cutoff (3 hours) are demo values, not NUST policy.
