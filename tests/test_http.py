"""Integration tests with an isolated, temporary database.

Run from repository root: python3 tests/test_http.py build/rest_server
Stop any other process listening on port 8080 before starting.
"""
import json
import pathlib
import shutil
import socket
import sqlite3
import subprocess
import sys
import tempfile
import time
import urllib.request
import urllib.error

ROOT = pathlib.Path(__file__).resolve().parents[1]
BIN = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else ROOT / "build/rest_server").resolve()
API = "/api/v1.1"
BASE = "http://127.0.0.1:8080"
INPUT = dict(additional_revenue=1000000, useful_life=5,
             royalty_rate=.15, discount_rate=.1, risk_factor=.3)
results = []
def request(path, body=None, token=None, method=None, raw=None):
    headers = {"Content-Type": "application/json"}
    if token: headers["Authorization"] = "Bearer " + token
    data = raw.encode() if raw is not None else (
        None if body is None else json.dumps(body).encode())
    req = urllib.request.Request(BASE + path, data=data, headers=headers, method=method)
    try:
        with urllib.request.urlopen(req, timeout=5) as res:
            return res.status, (res.read().decode() if path == "/" else json.loads(res.read()))
    except urllib.error.HTTPError as ex:
        return ex.code, json.loads(ex.read())
def test(name, actual, expected):
    ok = actual == expected
    results.append({"name": name, "passed": ok})
    print(f"{'PASS' if ok else 'FAIL'} {name}" + ("" if ok else f": {actual!r} != {expected!r}"), flush=True)
def login(name, password=None):
    status, body = request(API+"/auth/login", {"username":name,"password":password or name})
    if status != 200: raise RuntimeError(f"Login failed: {name}, {status}")
    return body["token"]
def run(tmp):
    test("health", request("/health")[0], 200)
    status, html = request("/")
    test("frontend served", status == 200 and "additional_revenue" in html and
         "run-tests-individual" in html, True)
    test("guest counters", request(API+"/counters")[0], 200)
    test("guest history", request(API+"/history")[0], 200)
    test("register", request(API+"/auth/register", {"username":"tester","password":"test123"})[0], 201)
    test("duplicate registration", request(API+"/auth/register", {"username":"tester","password":"test123"})[0], 409)
    test("invalid credentials", request(API+"/auth/login", {"username":"user1","password":"wrong"})[0], 401)
    user, admin, owner = login("user1"), login("admin1"), login("owner1")
    tester = login("tester","test123")
    test("profile", request(API+"/auth/profile", token=user)[1]["role"], "user")
    test("refresh", request(API+"/auth/refresh", {},user)[0], 200)
    test("guest cannot calculate", request(API+"/works/calc-individual",INPUT)[0],401)
    status, out = request(API+"/works/calc-individual",INPUT,user)
    test("control 1, HTTP",status,200)
    test("control 1, response",out,{"ip_value":"Стоимость ИС: 278622.83",
        "royalty_rate":"Ставка роялти: 15.0%","valuation_period":"Период оценки: 5 лет",
        "npv":"Чистая приведенная стоимость: 398032.61"})
    d2 = dict(additional_revenue=500000,useful_life=7,royalty_rate=.12,discount_rate=.08,risk_factor=.25)
    status,out2 = request(API+"/works/calc-individual",d2,user)
    test("control 2",status==200 and out2=={"ip_value":"Стоимость ИС: 175714.99",
        "royalty_rate":"Ставка роялти: 12.0%","valuation_period":"Период оценки: 7 лет",
        "npv":"Чистая приведенная стоимость: 234286.65"},True)
    test("demo calc",request(API+"/works/calc",{"data":[1,2,3]}, user)[0],200)
    status,hist = request(API+"/works/history-individual",token=user)
    test("only individual calculation history", status==200 and len(hist)==2 and
         hist[0]["input"]==d2 and hist[0]["result"]==out2,True)
    test("only demo calculation history",len(request(API+"/works/history",token=user)[1]),1)
    test("admin personal history isolation", request(API+"/works/history-individual",token=admin)[1],[])
    test("limit lower bound",len(request(API+"/works/history-individual?limit=-1",token=user)[1]),1)
    test("invalid limit",request(API+"/works/history-individual?limit=abcd",token=user)[0],400)
    status,err=request(API+"/works/calc-individual",dict(INPUT,risk_factor=0),user)
    test("validation status and message", (status,err.get("error")),(400,"risk_factor must be in [0.1, 1]"))
    test("failed calc not saved",len(request(API+"/works/history-individual",token=user)[1]),2)
    test("failed validation counter",request(API+"/counters")[1]["failed_validations"],1)
    for name,b in [
        ("duplicate key", json.dumps(INPUT)[:-1]+',"risk_factor":0.3}'),
        ("missing key",json.dumps({k:v for k,v in INPUT.items() if k != "risk_factor"})),
        ("string number",json.dumps(dict(INPUT,additional_revenue="1000000"))),
        ("malformed JSON",json.dumps(INPUT)[:-1]),
        ("NaN",json.dumps(dict(INPUT,royalty_rate=float("nan")))),
        ("negative revenue",json.dumps(dict(INPUT,additional_revenue=-1))),
        ("fractional life",json.dumps(dict(INPUT,useful_life=2.5))),
        ("excessively long token",json.dumps(INPUT).replace("1000000","1"*20000)),
    ]:
        test(name,request(API+"/works/calc-individual",token=user,method="POST",raw=b)[0],400)
    test("guest denied users",request(API+"/auth/users")[0],401)
    test("user denied users",request(API+"/auth/users",token=user)[0],403)
    test("admin users",request(API+"/auth/users",token=admin)[0],200)
    test("guest denied stats",request(API+"/admin/stats")[0],401)
    test("user denied stats",request(API+"/admin/stats",token=user)[0],403)
    status,logs=request(API+"/admin/stats",token=admin)
    test("admin logs with datetime",status==200 and len(logs)>0 and all(x["datetime"] for x in logs),True)
    test("guest denied original tests",request(API+"/admin/run-tests")[0],401)
    test("user denied original tests",request(API+"/admin/run-tests",token=user)[0],403)
    status,rep=request(API+"/admin/run-tests",token=admin)
    test("20 original self-tests",status==200 and rep["passed"]==20,True)
    test("guest denied variant tests",request(API+"/admin/run-tests-individual")[0],401)
    test("user denied variant tests",request(API+"/admin/run-tests-individual",token=user)[0],403)
    for role,token in [("admin",admin),("owner",owner)]:
        status,rep=request(API+"/admin/run-tests-individual",token=token)
        test(role+" 20 variant self-tests",status==200 and rep["total_tests"]==20 and rep["passed"]==20,True)
    # Isolated fixture: second admin. Never manipulates the user's real database.
    with sqlite3.connect(tmp/"data/rest.db") as db:
        db.execute("INSERT INTO users(username,password,role) SELECT 'admin2',password,'admin' FROM users WHERE username='admin1'")
    test("admin cannot change owner password",request(API+"/auth/users/password",
        {"username":"owner1","new_password":"newpass"},admin,"PUT")[0],403)
    test("admin cannot change other admin password",request(API+"/auth/users/password",
        {"username":"admin2","new_password":"newpass"},admin,"PUT")[0],403)
    test("admin cannot delete other admin",request(API+"/auth/users",
        {"username":"admin2"},admin,"DELETE")[0],403)
    test("owner1 protected from deletion",request(API+"/auth/users",
        {"username":"owner1"},owner,"DELETE")[0],400)
    test("owner can delete admin fixture",request(API+"/auth/users",
        {"username":"admin2"},owner,"DELETE")[0],200)
    test("admin can change user password",request(API+"/auth/users/password",
        {"username":"tester","new_password":"test456"},admin,"PUT")[0],200)
    test("password change revokes old session",request(API+"/auth/profile",token=tester)[0],401)
    tester = login("tester","test456")
    test("user can change own password",request(API+"/auth/users/password",
        {"new_password":"test789"},tester,"PUT")[0],200)
    test("admin can delete user fixture",request(API+"/auth/users",
        {"username":"tester"},admin,"DELETE")[0],200)
    test("logout",request(API+"/auth/logout",{},user)[0],200)
    test("revoked session",request(API+"/auth/profile",token=user)[0],401)

def main():
    if not BIN.is_file(): raise SystemExit(f"Build first: {BIN}")
    with socket.socket() as sock:
        try: sock.bind(("127.0.0.1",8080))
        except OSError: raise SystemExit("Port 8080 occupied; stop the other server first.")
    with tempfile.TemporaryDirectory(prefix="rest-c-test-") as name:
        tmp=pathlib.Path(name)
        shutil.copytree(ROOT/"frontend",tmp/"frontend")
        with (tmp/"server.log").open("w+") as log:
            p=subprocess.Popen([str(BIN)],cwd=tmp,stdout=log,stderr=subprocess.STDOUT)
            try:
                for _ in range(60):
                    if p.poll() is not None: raise RuntimeError("Server exited")
                    try:
                        if request("/health")[0] == 200: break
                    except Exception: time.sleep(.1)
                else: raise RuntimeError("Server did not start")
                run(tmp)
            finally:
                p.terminate();p.wait(timeout=10)
        passed=sum(t["passed"] for t in results)
        print(f"HTTP integration: {passed}/{len(results)}")
        return 0 if passed==len(results) else 1
if __name__=="__main__":
    sys.exit(main())
