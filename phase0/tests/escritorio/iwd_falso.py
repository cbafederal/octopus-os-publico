#!/usr/bin/env python3
"""iwd de mentira para probar el panel lateral sin placa de Wi-Fi: mismos objetos y métodos D-Bus que usa octo-lado.
Uso: iwd_falso.py DIRECCION_DEL_BUS ARCHIVO_REGISTRO. La clave buena de «Casa Nico» es clave-buena-123."""
import sys, dbus, dbus.service, dbus.mainloop.glib
from gi.repository import GLib
I = "net.connman.iwd"; dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
bus = dbus.bus.BusConnection(sys.argv[1]); reg = open(sys.argv[2], "a", buffering=1); nombre = dbus.service.BusName(I, bus)
S, D = "/net/connman/iwd/0/3", "/net/connman/iwd/0/3"
R = {S + "/a": ["Casa Nico", "psk", -4800, None], S + "/b": ["Local Nueva Cordoba", "psk", -6000, "/known/b"], S + "/c": ["Cafe <b>abierto</b>", "open", -7000, None],
     S + "/d": ["Empresa", "8021x", -7900, None], S + "/e": ["Vecino con un nombre larguisimo 5G", "psk", -8000, None]}
est = {"actual": None, "agente": None, "prendido": True}
O = lambda s: dbus.ObjectPath(s)


class Error(dbus.DBusException):
    def __init__(self, n): super().__init__(n); self._dbus_error_name = I + "." + n


class Raiz(dbus.service.Object):
    @dbus.service.method("org.freedesktop.DBus.ObjectManager", out_signature="a{oa{sa{sv}}}")
    def GetManagedObjects(self):
        o = {O(D): {I + ".Device": {"Name": "wlan0", "Powered": dbus.Boolean(est["prendido"])}}}
        if est["prendido"]:
            o[O(S)][I + ".Station"] = {"Scanning": dbus.Boolean(False), "State": "connected" if est["actual"] else "disconnected"}
            for p, (n, t, _, k) in R.items():
                v = {"Name": n, "Type": t, "Connected": dbus.Boolean(est["actual"] == p)}
                if k: v["KnownNetwork"] = O(k)
                o[O(p)] = {I + ".Network": v}
        return o


class Agentes(dbus.service.Object):
    @dbus.service.method(I + ".AgentManager", in_signature="o", sender_keyword="q")
    def RegisterAgent(self, p, q=None): est["agente"] = (q, p); reg.write("agente\n")


class Estacion(dbus.service.Object):
    @dbus.service.method(I + ".Station", out_signature="a(on)")
    def GetOrderedNetworks(self): return [(O(p), dbus.Int16(v[2])) for p, v in sorted(R.items(), key=lambda x: (x[0] != est["actual"], -x[1][2]))]
    @dbus.service.method(I + ".Station")
    def Scan(self): reg.write("scan\n")
    @dbus.service.method(I + ".Station")
    def Disconnect(self): est["actual"] = None; reg.write("desconectar\n")
    @dbus.service.method("org.freedesktop.DBus.Properties", in_signature="ssv")
    def Set(self, i, p, v): est["prendido"] = bool(v); est["actual"] = None; reg.write(f"prendido {bool(v)}\n")


class Red(dbus.service.Object):
    def __init__(self, b, p): self.p = p; super().__init__(b, p)
    def _fin(self, bien, si, no):
        def f():
            if bien: est["actual"] = self.p; R[self.p][3] = R[self.p][3] or "/known/" + self.p[-1]; reg.write(f"conectada {R[self.p][0]}\n"); si()
            else: reg.write(f"fallo {R[self.p][0]}\n"); no(Error("Failed"))
        GLib.timeout_add(1500, f)
    @dbus.service.method(I + ".Network", async_callbacks=("si", "no"))
    def Connect(self, si, no):
        n, t, _, k = R[self.p]
        if t == "8021x": return no(Error("NotConfigured"))
        if t == "open" or k: return self._fin(True, si, no)
        q, a = est["agente"]; ob = bus.get_object(q, a, introspect=False)
        ob.RequestPassphrase(O(self.p), dbus_interface=I + ".Agent", reply_handler=lambda c: self._fin(c == "clave-buena-123", si, no), error_handler=lambda e: no(Error("Aborted")))


class Conocida(dbus.service.Object):
    @dbus.service.method(I + ".KnownNetwork", path_keyword="ruta")
    def Forget(self, ruta=None):
        for v in R.values():
            if v[3] == ruta: v[3] = None; reg.write(f"olvidada {v[0]}\n")
        if est["actual"] and not R[est["actual"]][3]: est["actual"] = None


Raiz(bus, "/"); Agentes(bus, "/net/connman/iwd"); Estacion(bus, S)
x = [Red(bus, p) for p in R] + [Conocida(bus, "/known/" + p[-1]) for p in R]
print("listo", flush=True); GLib.MainLoop().run()
