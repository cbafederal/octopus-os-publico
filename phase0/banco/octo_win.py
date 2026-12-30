# -*- coding: utf-8 -*-
"""
octo_win: tentáculo Windows del banco (el equivalente de octo-linux en OCTOPUS).

La IA usa las mismas acciones del catálogo (linux_diagnostico, linux_ver, linux_cambiar, linux_comandos,
linux_cambios, linux_deshacer, escanear_red), pero acá manejan Windows de verdad:
- MIRAR (libre): lista cerrada de comandos de Windows y consultas propias. Sin shell, sin comodines.
- CAMBIAR (con permiso): lista cerrada. Antes: punto de restauración de Windows (si se puede) y punto de retorno
  propio con el estado de lo que se toca. Después: verificación independiente; si no se cumplió, vuelve atrás solo.
  Todo cambio se puede deshacer después con linux_deshacer.
- PROHIBIDO: formatear, discos, arranque, antivirus/firewall, borrar archivos, registro, shells, apagar.
- RED: escanea solo la red privada propia (equipos, nombres, puertos), solo mira, queda registrado.

Solo biblioteca estándar. Autor: Nicolás Bergese. Proyecto OCTOPUS OS.
"""
import base64, concurrent.futures as cf, html, ipaddress, json, os, re, shutil, socket, subprocess, time
from datetime import datetime

ES_WIN = os.name == "nt"
RAIZ = None
_registrar = None
_punto_hecho = None                     # resultado del punto de restauración de esta sesión


def activo():
    """En Windows siempre; en Linux solo para pruebas (OCTO_WIN=1 con comandos falsos en el PATH)."""
    return ES_WIN or os.environ.get("OCTO_WIN") == "1"


def iniciar(raiz, registrar):
    global RAIZ, _registrar
    RAIZ, _registrar = raiz, registrar
    os.makedirs(os.path.join(RAIZ, "cambios"), exist_ok=True)
    os.makedirs(os.path.join(RAIZ, "red"), exist_ok=True)


def _reg(evento, detalle=""):
    if _registrar:
        _registrar("windows", evento, detalle)


# ---------------------------------------------------------------- textos para la IA (reemplazan los de Linux en el banco)
DESC = {
    "linux_diagnostico": "informe completo de este Windows sin cambiar nada: sistema, modelo, CPU, RAM, video y su driver, discos, "
                         "dispositivos con error (con su id), adaptadores de red, IP, puerta de enlace, DNS, Wi-Fi, servicios automáticos "
                         "detenidos, errores recientes del sistema, plan de energía, batería y si hay permisos de administrador. Empezá por acá",
    "linux_ver": "corre UN comando de Windows que SOLO MIRA, sin shell (lista en linux_comandos). Ej: 'equipo', 'dispositivos', 'drivers', "
                 "'servicios', 'servicio Spooler', 'programas', 'eventos', 'wifi', 'wifi redes', 'wifi perfiles', 'red', 'energia', 'brillo', "
                 "'volumen', 'procesos', 'inicio', 'ipconfig /all', 'netsh wlan show interfaces', 'driverquery /v', "
                 "'pnputil /enum-devices /problem', 'winget search NOMBRE', 'winget upgrade', 'ping -n 4 HOST'",
    "linux_cambiar": "corre UN cambio de Windows de la lista de linux_comandos: 'servicio reiniciar|iniciar|detener NOMBRE', "
                     "'servicio inicio NOMBRE automatico|manual|deshabilitado', 'red activar|desactivar \"ADAPTADOR\"', 'red renovar', "
                     "'red dns limpiar', 'wifi conectar PERFIL', 'wifi desconectar', 'winget instalar ID', 'winget actualizar ID', "
                     "'dispositivo reiniciar|activar|desactivar ID', 'dispositivos buscar', 'energia plan equilibrado|alto|ahorro', "
                     "'energia pantalla MINUTOS', 'energia suspender MINUTOS', 'brillo N', 'volumen N'. Antes hace punto de restauración "
                     "y punto de retorno, después verifica y si no se cumplió vuelve atrás solo. Lo que no está en la lista queda prohibido",
    "linux_comandos": "lista los comandos de Windows permitidos: cuáles solo miran y cuáles piden permiso",
    "linux_cambios": "lista los cambios hechos a Windows, con su punto de retorno y si se pueden deshacer",
    "linux_deshacer": "vuelve al punto de retorno de un cambio de Windows: 'dato' = ID (de linux_cambios) o vacío para el último",
    "escanear_red": "escanea la red privada propia (la del equipo, nunca otra): equipos, nombres, MAC y puertos abiertos, más el Wi-Fi "
                    "al que está conectado. Solo mira; guarda el informe y queda registrado",
}

REGLAS_PLAN = (
    "Este equipo es un Windows real (banco de pruebas de OCTOPUS): las acciones linux_* manejan Windows con la lista cerrada de linux_comandos.\n"
    "Para arreglar o ajustar el equipo (Wi-Fi, red, drivers, dispositivos, servicios, programas, energía, brillo, volumen):\n"
    "- Primero observá: linux_diagnostico y linux_ver. No propongas cambios si faltan datos; en ese caso el plan es solo de observación "
    "y en el próximo intento vas a tener los resultados.\n"
    "- Identificá dispositivos por su id (lo da 'dispositivos') y su código de error; servicios por su nombre corto (lo da 'servicios'). "
    "No adivines por marca o modelo.\n"
    "- linux_ver y linux_cambiar reciben UN comando de la lista, sin shell: nada de |, ;, &&, >, %, $() ni comodines. "
    "Los nombres con espacios van entre comillas dobles.\n"
    "- Cada linux_cambiar pide permiso al dueño, hace punto de restauración de Windows (si se puede) y punto de retorno propio, verifica, "
    "y si no se cumplió vuelve atrás solo. Proponé la reparación mínima, un cambio por paso.\n"
    "- Lo prohibido (formatear, discos, arranque, antivirus o firewall, borrar archivos, registro, cmd/powershell, apagar) es para detenerse: "
    "no busques otro camino.\n"
    "- Nunca pongas claves, tokens ni contraseñas en ningún campo. Solo te conectás a redes Wi-Fi ya guardadas ('wifi perfiles'); "
    "una red nueva con clave la conecta el dueño desde Windows.\n"
    "- Programas: primero 'winget search NOMBRE' y después 'winget instalar ID' con el Id exacto que salió.\n"
    "- Brillo 'brillo N' y volumen 'volumen N' (0 a 100). Plan de energía 'energia plan equilibrado|alto|ahorro'.\n"
    "- Para ver equipos de la red propia usá escanear_red (pide permiso).\n"
    "- Si algo ya falló, no repitas lo mismo sin evidencia nueva.\n"
    "- Si el dueño pide un comando para copiar y pegar, igual usá estas acciones.")


def reglas_plan(fmt_linux):
    """Cambia la parte de Linux del prompt del planificador por la de Windows. Si no encuentra la marca, agrega al final."""
    i = fmt_linux.find("Para arreglar el equipo")
    if i < 0:
        return fmt_linux + "\n" + REGLAS_PLAN.replace("%", "%%")
    return fmt_linux[:i] + REGLAS_PLAN.replace("%", "%%")


# ---------------------------------------------------------------- correr comandos (sin shell)
def _correr(argv, tiempo=60, env_extra=None, entrada=None):
    env = dict(os.environ)
    env.update(env_extra or {})
    kw = dict(stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.PIPE if entrada else subprocess.DEVNULL,
              timeout=tiempo, env=env, shell=False)
    if ES_WIN:
        kw["creationflags"] = 0x08000000                  # CREATE_NO_WINDOW
    try:
        p = subprocess.run(argv, input=entrada, **kw)
    except FileNotFoundError:
        return 127, f"no está el comando «{argv[0]}» en este Windows"
    except subprocess.TimeoutExpired:
        return 124, f"«{argv[0]}» tardó más de {tiempo} s: lo corté"
    crudo = p.stdout or b""
    try:
        txt = crudo.decode("utf-8")
    except UnicodeDecodeError:
        txt = crudo.decode("oem" if ES_WIN else "latin-1", "replace")
    txt = txt.replace("\r\n", "\n").replace("\r", "\n")
    if len(txt) > 14000:
        txt = txt[:14000] + "\n(…salida cortada)"
    return p.returncode, txt


PS_INICIO = ("$ProgressPreference='SilentlyContinue'; try{[Console]::OutputEncoding=[Text.Encoding]::UTF8}catch{}; "
             "$ErrorActionPreference='SilentlyContinue'\n")


def _ps(nombre, *params, tiempo=90):
    """Corre un script fijo de PowerShell. Los datos viajan por variables de entorno (OCTO_P1…): nunca se pegan al código."""
    script = f"# octo:{nombre}\n" + PS_INICIO + PS[nombre]
    env = {f"OCTO_P{i + 1}": str(v) for i, v in enumerate(params)}
    exe = "powershell" if (ES_WIN or not shutil.which("pwsh")) else "pwsh"
    # -EncodedCommand (UTF-16 en base64): sin líos de comillas, saltos de renglón ni acentos en la línea de comandos de Windows
    cod = base64.b64encode(script.encode("utf-16-le")).decode("ascii")
    rc, txt = _correr([exe, "-NoProfile", "-NonInteractive", "-ExecutionPolicy", "Bypass", "-OutputFormat", "Text", "-EncodedCommand", cod], tiempo, env)
    return rc, _sin_clixml(txt)


def _sin_clixml(txt):
    """PowerShell 5.1 a veces mete en la salida avisos en XML (#< CLIXML ... <Objs>…</Objs>): se sacan y queda el texto de los errores."""
    if "#< CLIXML" not in txt:
        return txt
    errores = [html.unescape(re.sub(r"_x000D__x000A_|_x000A_", "", m)) for m in re.findall(r'<S S="Error">(.*?)</S>', txt, re.S)]
    limpio = re.sub(r"#< CLIXML\n?|<Objs[^>]*>.*?</Objs>", "", txt, flags=re.S).strip("\n")
    return "\n".join(x for x in [limpio] + ["".join(errores).strip()] if x)


PS = {
    "equipo": r'''
$o=Get-CimInstance Win32_OperatingSystem; $c=Get-CimInstance Win32_ComputerSystem
"sistema: $($o.Caption) $($o.Version) (build $($o.BuildNumber)) $($o.OSArchitecture)"
"modelo: $($c.Manufacturer) $($c.Model)"
Get-CimInstance Win32_Processor | ForEach-Object { "cpu: $($_.Name.Trim()) · $($_.NumberOfCores) núcleos / $($_.NumberOfLogicalProcessors) hilos" }
"ram: {0:N1} GB, libre {1:N1} GB" -f ($c.TotalPhysicalMemory/1GB), ($o.FreePhysicalMemory/1MB)
Get-CimInstance Win32_VideoController | ForEach-Object { "video: $($_.Name) · driver $($_.DriverVersion) · $($_.CurrentHorizontalResolution)x$($_.CurrentVerticalResolution)" }
$b=Get-CimInstance Win32_BIOS; "bios: $($b.Manufacturer) $($b.SMBIOSBIOSVersion)"
Get-CimInstance Win32_LogicalDisk -Filter 'DriveType=3' | ForEach-Object { "disco $($_.DeviceID) {0:N0} GB, libres {1:N0} GB" -f ($_.Size/1GB),($_.FreeSpace/1GB) }
Get-CimInstance Win32_Battery | ForEach-Object { "batería: $($_.EstimatedChargeRemaining)% (estado $($_.BatteryStatus))" }
"prendida desde: $($o.LastBootUpTime)"
''',
    "dispositivos": r'''
$cod=@{1='mal configurado';3='driver dañado o falta memoria';10='no puede iniciar';12='sin recursos libres';14='hay que reiniciar';18='reinstalar driver';19='registro dañado';21='Windows lo está quitando';22='deshabilitado';24='no está presente o falta driver';28='sin driver';31='driver no carga';32='servicio del driver deshabilitado';37='el driver falló';39='driver dañado o falta';43='se detuvo por un error';45='desconectado';52='firma del driver no válida'}
$d = Get-PnpDevice -PresentOnly | Where-Object { $_.Status -ne 'OK' }
if ($env:OCTO_P1 -eq 'todos') { $d = Get-PnpDevice -PresentOnly | Sort-Object Class }
if (-not $d) { 'Todos los dispositivos presentes funcionan (estado OK).' } else {
  $d | ForEach-Object { $e=$_.ConfigManagerErrorCode; "$($_.Status) · $($_.Class) · $($_.FriendlyName)$(if($e){" · código $e ($($cod[[int]$e]))"})`n   id: $($_.InstanceId)" } }
''',
    "drivers": r'''
Get-CimInstance Win32_PnPSignedDriver | Where-Object { $_.DeviceName -and $_.DriverProviderName -ne 'Microsoft' } | Sort-Object DeviceClass |
  ForEach-Object { "$($_.DeviceClass) · $($_.DeviceName) · $($_.DriverProviderName) $($_.DriverVersion)$(if($_.DriverDate){' · ' + $_.DriverDate.ToString('yyyy-MM-dd')})" }
'(los drivers de Microsoft no se listan: son los de fábrica)'
''',
    "servicios": r'''
if ($env:OCTO_P1 -eq 'todos') { Get-Service | Sort-Object Status,Name | ForEach-Object { "$($_.Status) · $($_.StartType) · $($_.Name) ($($_.DisplayName))" }; return }
$a = @(Get-Service | Where-Object { $_.StartType -eq 'Automatic' -and $_.Status -ne 'Running' })
"Servicios automáticos detenidos: $($a.Count) (varios es normal: arrancan solos cuando hacen falta)"
$a | ForEach-Object { " · $($_.Name) ($($_.DisplayName))" }
"En marcha: $(@(Get-Service | Where-Object Status -eq 'Running').Count) servicios"
''',
    "servicio": r'''
$s = Get-Service -Name $env:OCTO_P1 -ErrorAction Stop
"$($s.Name) ($($s.DisplayName)): $($s.Status), inicio $($s.StartType)"
$w = Get-CimInstance Win32_Service -Filter "Name='$($s.Name)'"; if ($w) { "programa: $($w.PathName)"; "descripción: $($w.Description)" }
if ($s.DependentServices) { "dependen de él: " + (($s.DependentServices | ForEach-Object Name) -join ', ') }
if ($s.ServicesDependedOn) { "necesita: " + (($s.ServicesDependedOn | ForEach-Object Name) -join ', ') }
''',
    "programas": r'''
$k='HKLM:\Software\Microsoft\Windows\CurrentVersion\Uninstall\*','HKLM:\Software\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\*','HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\*'
Get-ItemProperty $k | Where-Object { $_.DisplayName -and -not $_.SystemComponent } | Sort-Object DisplayName -Unique | ForEach-Object { "$($_.DisplayName) $($_.DisplayVersion) · $($_.Publisher)" }
''',
    "inicio": r'''
$i = Get-CimInstance Win32_StartupCommand; if (-not $i) { 'No hay programas que arranquen con Windows.' }
$i | ForEach-Object { "$($_.Name) · $($_.Location) · $($_.Command)" }
''',
    "eventos": r'''
$l = if ($env:OCTO_P1 -eq 'aplicacion') { 'Application' } else { 'System' }
$e = Get-WinEvent -FilterHashtable @{LogName=$l; Level=1,2; StartTime=(Get-Date).AddDays(-3)} -MaxEvents 25
if (-not $e) { "Sin errores en el registro $l en los últimos 3 días." }
$e | ForEach-Object { "$($_.TimeCreated.ToString('dd/MM HH:mm')) · $($_.ProviderName) · id $($_.Id) · $((($_.Message -split "`n")[0]).Trim())" }
''',
    "procesos": r'''
Get-Process | Sort-Object WS -Descending | Select-Object -First 15 | ForEach-Object { "{0,-30} RAM {1,7:N0} MB · CPU {2,9:N1} s" -f $_.ProcessName, ($_.WS/1MB), $_.CPU }
''',
    "admin": r'''
$p = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
if ($p.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) { 'administrador: sí' } else { 'administrador: no (abrí iniciar-admin.cmd para poder cambiar servicios, red y dispositivos)' }
''',
    "puntos": r'''
$r = Get-ComputerRestorePoint -ErrorAction Stop
if (-not $r) { 'No hay puntos de restauración (o la protección del sistema está apagada).' }
$r | Select-Object -Last 10 | ForEach-Object { "$($_.SequenceNumber) · $($_.ConvertToDateTime($_.CreationTime)) · $($_.Description)" }
''',
    "red": r'''
Get-NetAdapter | Sort-Object Status | ForEach-Object { "adaptador: `"$($_.Name)`" · $($_.Status) · $($_.LinkSpeed) · $($_.InterfaceDescription)" }
Get-NetIPConfiguration | Where-Object { $_.IPv4Address } | ForEach-Object {
  "ip: $($_.InterfaceAlias) · $(($_.IPv4Address | ForEach-Object { $_.IPAddress + '/' + $_.PrefixLength }) -join ', ') · puerta $($_.IPv4DefaultGateway.NextHop) · dns $(($_.DNSServer | Where-Object AddressFamily -eq 2 | ForEach-Object { $_.ServerAddresses }) -join ', ')" }
''',
    "red_propia": r'''
Get-NetIPConfiguration | Where-Object { $_.IPv4DefaultGateway -and $_.NetAdapter.Status -eq 'Up' } | ForEach-Object {
  $ip = $_.IPv4Address | Select-Object -First 1; "$($ip.IPAddress)|$($ip.PrefixLength)|$($_.IPv4DefaultGateway.NextHop)|$($_.InterfaceAlias)" }
''',
    "diagnostico": r'''
'== equipo'
$o=Get-CimInstance Win32_OperatingSystem; $c=Get-CimInstance Win32_ComputerSystem
"sistema: $($o.Caption) build $($o.BuildNumber) · modelo: $($c.Manufacturer) $($c.Model)"
"ram: {0:N1} GB, libre {1:N1} GB · prendida desde $($o.LastBootUpTime)" -f ($c.TotalPhysicalMemory/1GB), ($o.FreePhysicalMemory/1MB)
Get-CimInstance Win32_VideoController | ForEach-Object { "video: $($_.Name) · driver $($_.DriverVersion)" }
Get-CimInstance Win32_LogicalDisk -Filter 'DriveType=3' | ForEach-Object { "disco $($_.DeviceID) libres {0:N0} de {1:N0} GB" -f ($_.FreeSpace/1GB),($_.Size/1GB) }
Get-CimInstance Win32_Battery | ForEach-Object { "batería: $($_.EstimatedChargeRemaining)%" }
$p = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
"administrador: $(if($p.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)){'sí'}else{'no'})"
'== dispositivos con error'
$d = Get-PnpDevice -PresentOnly | Where-Object { $_.Status -ne 'OK' }
if (-not $d) { 'ninguno' } else { $d | ForEach-Object { "$($_.Class) · $($_.FriendlyName) · código $($_.ConfigManagerErrorCode) · id: $($_.InstanceId)" } }
'== red'
Get-NetAdapter | ForEach-Object { "adaptador: `"$($_.Name)`" · $($_.Status) · $($_.LinkSpeed) · $($_.InterfaceDescription)" }
Get-NetIPConfiguration | Where-Object { $_.IPv4Address } | ForEach-Object {
  "ip: $($_.InterfaceAlias) · $(($_.IPv4Address | ForEach-Object IPAddress) -join ', ') · puerta $($_.IPv4DefaultGateway.NextHop) · dns $(($_.DNSServer | Where-Object AddressFamily -eq 2 | ForEach-Object { $_.ServerAddresses }) -join ', ')" }
'== wifi'
(netsh wlan show interfaces) -match '^\s*(Nombre|Name|Estado|State|SSID|Se.al|Signal|Autenticaci.n|Authentication|Canal|Channel|Velocidad|Receive|Transmit)' | ForEach-Object { $_.Trim() }
'== servicios automáticos detenidos'
$s = @(Get-Service | Where-Object { $_.StartType -eq 'Automatic' -and $_.Status -ne 'Running' })
"$($s.Count) (varios es normal): " + (($s | Select-Object -First 12 | ForEach-Object Name) -join ', ')
'== errores del sistema (24 h)'
$e = Get-WinEvent -FilterHashtable @{LogName='System'; Level=1,2; StartTime=(Get-Date).AddDays(-1)} -MaxEvents 8
if (-not $e) { 'ninguno' } else { $e | ForEach-Object { "$($_.TimeCreated.ToString('dd/MM HH:mm')) · $($_.ProviderName) · id $($_.Id) · $((($_.Message -split "`n")[0]).Trim())" } }
'== energía'
(powercfg /getactivescheme) -join ' '
''',
    "servicio_estado": r'''
$s = Get-Service -Name $env:OCTO_P1 -ErrorAction Stop; "$($s.Status)|$($s.StartType)|$($s.DisplayName)"
''',
    "servicio_cambiar": r'''
$ErrorActionPreference='Stop'
try { $n=$env:OCTO_P1
  switch ($env:OCTO_P2) { 'iniciar' {Start-Service -Name $n} 'detener' {Stop-Service -Name $n} 'reiniciar' {Restart-Service -Name $n}
    'automatico' {Set-Service -Name $n -StartupType Automatic} 'manual' {Set-Service -Name $n -StartupType Manual} 'deshabilitado' {Set-Service -Name $n -StartupType Disabled} }
  'OK' } catch { "ERROR: $($_.Exception.Message)"; exit 1 }
''',
    "adaptador_estado": r'''
$a = Get-NetAdapter -Name $env:OCTO_P1 -ErrorAction Stop; "$($a.AdminStatus)|$($a.Status)|$($a.InterfaceDescription)"
''',
    "adaptador_cambiar": r'''
$ErrorActionPreference='Stop'
try { if ($env:OCTO_P2 -eq 'activar') { Enable-NetAdapter -Name $env:OCTO_P1 -Confirm:$false } else { Disable-NetAdapter -Name $env:OCTO_P1 -Confirm:$false }; 'OK' }
catch { "ERROR: $($_.Exception.Message)"; exit 1 }
''',
    "dispositivo_estado": r'''
$d = Get-PnpDevice -InstanceId $env:OCTO_P1 -ErrorAction Stop; "$($d.ConfigManagerErrorCode)|$($d.Class)|$($d.Status)|$($d.FriendlyName)"
''',
    "dispositivo_cambiar": r'''
$ErrorActionPreference='Stop'
try { $i=$env:OCTO_P1
  if ($env:OCTO_P2 -eq 'desactivar' -or $env:OCTO_P2 -eq 'reiniciar') { Disable-PnpDevice -InstanceId $i -Confirm:$false }
  if ($env:OCTO_P2 -eq 'reiniciar') { Start-Sleep -Seconds 2 }
  if ($env:OCTO_P2 -eq 'activar' -or $env:OCTO_P2 -eq 'reiniciar') { Enable-PnpDevice -InstanceId $i -Confirm:$false }
  'OK' } catch { "ERROR: $($_.Exception.Message)"; exit 1 }
''',
    "brillo": r'''
$ErrorActionPreference='Stop'
try { $b = Get-CimInstance -Namespace root/WMI -ClassName WmiMonitorBrightness
  if ($env:OCTO_P1) { Get-CimInstance -Namespace root/WMI -ClassName WmiMonitorBrightnessMethods | ForEach-Object {
      Invoke-CimMethod -InputObject $_ -MethodName WmiSetBrightness -Arguments @{Timeout=1; Brightness=[byte][int]$env:OCTO_P1} | Out-Null }
    Start-Sleep -Milliseconds 600; $b = Get-CimInstance -Namespace root/WMI -ClassName WmiMonitorBrightness }
  "$(@($b)[0].CurrentBrightness)" }
catch { 'ERROR: esta pantalla no deja cambiar el brillo desde Windows (pasa en muchos monitores de escritorio y all-in-one)'; exit 1 }
''',
    "volumen": r'''
$ErrorActionPreference='Stop'
try {
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
[Guid("5CDF2C82-841E-4546-9722-0CF74078229A"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IAudioEndpointVolume { int f(); int g(); int h(); int i(); int SetMasterVolumeLevelScalar(float fLevel, Guid ctx); int j();
  int GetMasterVolumeLevelScalar(out float pfLevel); int k(); int l(); int m(); int n();
  int SetMute([MarshalAs(UnmanagedType.Bool)] bool bMute, Guid ctx); int GetMute([MarshalAs(UnmanagedType.Bool)] out bool pbMute); }
[Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IMMDevice { int Activate(ref Guid id, int clsCtx, IntPtr activationParams, out IAudioEndpointVolume aev); }
[Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IMMDeviceEnumerator { int f(); int GetDefaultAudioEndpoint(int dataFlow, int role, out IMMDevice endpoint); }
[ComImport, Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")] class MMDeviceEnumeratorComObject { }
public class OctoAudio {
  static IAudioEndpointVolume Vol() { var e = new MMDeviceEnumeratorComObject() as IMMDeviceEnumerator; IMMDevice d = null;
    Marshal.ThrowExceptionForHR(e.GetDefaultAudioEndpoint(0, 1, out d)); IAudioEndpointVolume v = null; var id = typeof(IAudioEndpointVolume).GUID;
    Marshal.ThrowExceptionForHR(d.Activate(ref id, 23, IntPtr.Zero, out v)); return v; }
  public static float Get() { float x = -1; Marshal.ThrowExceptionForHR(Vol().GetMasterVolumeLevelScalar(out x)); return x; }
  public static bool Muted() { bool m; Marshal.ThrowExceptionForHR(Vol().GetMute(out m)); return m; }
  public static void Set(float x) { Marshal.ThrowExceptionForHR(Vol().SetMasterVolumeLevelScalar(x, Guid.Empty)); }
  public static void Mute(bool m) { Marshal.ThrowExceptionForHR(Vol().SetMute(m, Guid.Empty)); }
}
'@
if ($env:OCTO_P1) { [OctoAudio]::Set([float]([int]$env:OCTO_P1 / 100.0)); if ($env:OCTO_P2) { [OctoAudio]::Mute($env:OCTO_P2 -eq 'si') } }
"$([math]::Round([OctoAudio]::Get() * 100))|$(if([OctoAudio]::Muted()){'si'}else{'no'})" }
catch { "ERROR: no pude manejar el volumen ($($_.Exception.Message))"; exit 1 }
''',
    "punto": r'''
$ErrorActionPreference='Stop'
try { Checkpoint-Computer -Description $env:OCTO_P1 -RestorePointType MODIFY_SETTINGS -WarningVariable w -WarningAction SilentlyContinue
  if ($w) { "YA: $w" } else { 'OK' } } catch { "ERROR: $($_.Exception.Message)"; exit 1 }
''',
}


# ---------------------------------------------------------------- administrador y punto de restauración
def es_admin():
    if not ES_WIN:
        return os.environ.get("OCTO_WIN_ADMIN") == "1"
    try:
        import ctypes
        return bool(ctypes.windll.shell32.IsUserAnAdmin())
    except Exception:
        return False


def punto_restauracion(motivo):
    """Una vez por sesión. Devuelve una frase para el informe; nunca frena el cambio (queda el punto de retorno propio)."""
    global _punto_hecho
    if _punto_hecho:
        return _punto_hecho
    if not es_admin():
        return "punto de restauración de Windows: no (hace falta abrir el banco como administrador); quedó el punto de retorno propio"
    rc, out = _ps("punto", ("OCTOPUS: " + motivo)[:60], tiempo=240)
    out = out.strip()
    if rc == 0 and out.startswith("OK"):
        _punto_hecho = "punto de restauración de Windows: hecho"
    elif rc == 0 and out.startswith("YA"):
        _punto_hecho = "punto de restauración de Windows: ya había uno de las últimas 24 h (Windows no deja hacer otro)"
    else:
        return f"punto de restauración de Windows: no se pudo ({out[:160]}); quedó el punto de retorno propio"
    _reg("punto_restauracion", _punto_hecho)
    return _punto_hecho


# ---------------------------------------------------------------- lista cerrada
_PROHIBIDO = [
    (r"\b(format|diskpart|chkdsk|defrag|mountvol|vssadmin|wbadmin|bcdedit|bcdboot|bootrec|bootsect|reagentc|cipher|manage-bde|"
     r"clean-disk|initialize-disk|clear-disk|set-partition|remove-partition|resize-partition)\b", "discos, particiones o arranque"),
    (r"\b(del|erase|rd|rmdir|remove-item|rm|ri|move-item|clear-content|takeown|icacls|attrib|robocopy)\b", "borrar o mover archivos"),
    (r"\b(reg|regedit|set-itemproperty|new-itemproperty|remove-itemproperty)\b", "tocar el registro de Windows"),
    (r"\b(set-mppreference|add-mppreference|remove-mppreference|mpcmdrun|windefend|wdnissvc|wdfilter|sense|securityhealthservice|wscsvc|"
     r"mpssvc|bfe|advfirewall|firewall)\b", "antivirus o firewall"),
    (r"\b(cmd|powershell|pwsh|wscript|cscript|mshta|rundll32|regsvr32|bash|wsl|start-process|invoke-expression|iex)\b", "abrir otra terminal o ejecutar código"),
    (r"\b(shutdown|restart-computer|stop-computer|logoff)\b", "apagar o reiniciar la computadora (lo hace solo el dueño)"),
    (r"\b(net\s+user|net\s+localgroup|add-localgroupmember|new-localuser|runas|sudo)\b", "usuarios o permisos"),
    (r"\b(winget\s+uninstall|winget\s+desinstalar|pnputil\s+/delete-driver|pnputil\s+/remove-device|sc\s+delete|sc\s+config|sc\s+stop|sc\s+start)\b",
     "quitar programas, drivers o servicios (sc solo mira: para cambiar usá 'servicio …')"),
    (r"key\s*=\s*clear", "mostrar claves de Wi-Fi"),
]

# Servicios que la IA no toca nunca (seguridad, núcleo de Windows y el arranque).
SERV_PROHIBIDOS = {s.lower() for s in (
    "WinDefend", "WdNisSvc", "WdFilter", "WdBoot", "Sense", "SecurityHealthService", "wscsvc", "mpssvc", "BFE", "EventLog", "RpcSs",
    "RpcEptMapper", "DcomLaunch", "LSM", "SamSs", "Winmgmt", "CryptSvc", "TrustedInstaller", "msiserver", "ProfSvc", "gpsvc", "Schedule",
    "Power", "PlugPlay", "BrokerInfrastructure", "SystemEventsBroker", "CoreMessagingRegistrar", "Dhcp", "Dnscache", "nsi", "Netlogon",
    "VaultSvc", "KeyIso", "WinHttpAutoProxySvc", "SgrmBroker", "wuauserv", "UsoSvc", "WaaSMedicSvc", "BITS", "vds", "VSS", "swprv")}
# Servicios que solo se pueden reiniciar (no detener ni deshabilitar).
SERV_SOLO_REINICIAR = {"dhcp", "dnscache", "wuauserv", "bits", "usosvc"}
# Clases de dispositivo que no se desactivan (se quedaría sin disco, teclado, mouse o pantalla).
CLASES_PROHIBIDAS = {"diskdrive", "hdc", "scsiadapter", "system", "processor", "computer", "volume", "volumesnapshot", "keyboard", "mouse",
                     "hidclass", "display", "firmware", "securitydevices", "softwaredevice", "storagevolume", "usb"}

PLANES = {"equilibrado": "381b4222-f694-41f0-9685-ff5bb260df2e", "alto": "8c5e7fda-e8bf-4a96-9a85-a6e23a8c635c",
          "ahorro": "a1841308-3541-4fab-bc81-f71556f20b4a"}

_PH = {
    "SERV": r"[A-Za-z0-9_.$-]{1,80}",
    "ID": r"[A-Za-z0-9][A-Za-z0-9._+-]{0,99}",
    "TXT": r"[\w .+#-]{1,60}",
    "HOST": r"[A-Za-z0-9][A-Za-z0-9.-]{0,252}",
    "IF": r"[\w .()#-]{1,60}",
    "PERFIL": r"[\w .()#'@-]{1,32}",
    "DEV": r"[A-Za-z0-9_\\&.{}#-]{3,200}",
    "N": r"\d{1,3}",
    "MIN": r"\d{1,4}",
    "PLAN": r"equilibrado|alto|ahorro|[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}",
}

# (patrón, tipo, explicación). tipo: "mirar" o "cambiar". Las palabras en {} son datos; en (a|b) opciones.
COMANDOS = [
    # --- consultas propias (mirar)
    ("equipo", "mirar", "sistema, modelo, CPU, RAM, video y su driver, BIOS, discos, batería"),
    ("dispositivos", "mirar", "dispositivos con error, con código y su id"),
    ("dispositivos todos", "mirar", "todos los dispositivos presentes"),
    ("drivers", "mirar", "drivers instalados que no son de Microsoft, con versión y fecha"),
    ("servicios", "mirar", "servicios automáticos que están detenidos"),
    ("servicios todos", "mirar", "todos los servicios con su estado"),
    ("servicio {SERV}", "mirar", "estado, inicio, programa y dependencias de un servicio"),
    ("programas", "mirar", "programas instalados"),
    ("inicio", "mirar", "programas que arrancan con Windows"),
    ("eventos", "mirar", "errores del sistema de los últimos 3 días"),
    ("eventos aplicacion", "mirar", "errores de programas de los últimos 3 días"),
    ("procesos", "mirar", "los 15 programas que más RAM usan"),
    ("red", "mirar", "adaptadores, IP, puerta de enlace y DNS"),
    ("wifi", "mirar", "Wi-Fi conectado: red, señal, seguridad, canal"),
    ("wifi redes", "mirar", "redes Wi-Fi cercanas (solo escucha)"),
    ("wifi perfiles", "mirar", "redes Wi-Fi guardadas en este Windows (sin claves)"),
    ("energia", "mirar", "planes de energía y cuál está activo"),
    ("brillo", "mirar", "brillo actual"),
    ("volumen", "mirar", "volumen actual"),
    ("admin", "mirar", "si el banco corre como administrador"),
    ("puntos", "mirar", "puntos de restauración de Windows (necesita administrador)"),
    ("actualizaciones", "mirar", "programas con versión nueva (winget upgrade)"),
    # --- comandos de Windows (mirar)
    ("ipconfig", "mirar", ""), ("ipconfig /all", "mirar", ""),
    ("netsh wlan show interfaces", "mirar", ""), ("netsh wlan show networks", "mirar", ""),
    ("netsh wlan show networks mode=bssid", "mirar", ""), ("netsh wlan show profiles", "mirar", ""),
    ("netsh wlan show drivers", "mirar", ""), ("netsh interface show interface", "mirar", ""),
    ("netsh interface ipv4 show config", "mirar", ""), ("route print", "mirar", ""), ("route print -4", "mirar", ""),
    ("arp -a", "mirar", ""), ("getmac /v", "mirar", ""), ("nslookup {HOST}", "mirar", ""), ("ping -n 4 {HOST}", "mirar", ""),
    ("ping {HOST}", "mirar", ""), ("tracert -d -h 15 {HOST}", "mirar", ""), ("netstat -an", "mirar", ""), ("netstat -ano", "mirar", ""),
    ("driverquery", "mirar", ""), ("driverquery /v", "mirar", ""),
    ("pnputil /enum-devices /problem", "mirar", ""), ("pnputil /enum-devices /connected", "mirar", ""), ("pnputil /enum-drivers", "mirar", ""),
    ("systeminfo", "mirar", ""), ("tasklist", "mirar", ""), ("tasklist /svc", "mirar", ""), ("hostname", "mirar", ""), ("whoami", "mirar", ""),
    ("powercfg /l", "mirar", ""), ("powercfg /list", "mirar", ""), ("powercfg /getactivescheme", "mirar", ""), ("powercfg /a", "mirar", ""),
    ("winget list", "mirar", ""), ("winget list {TXT}", "mirar", ""), ("winget search {TXT}", "mirar", ""), ("winget show {ID}", "mirar", ""),
    ("winget upgrade", "mirar", ""), ("sc query {SERV}", "mirar", ""), ("sc qc {SERV}", "mirar", ""),
    # --- cambios (piden permiso, con punto de retorno, verificación y vuelta atrás)
    ("servicio (iniciar|detener|reiniciar) {SERV}", "cambiar", "prende, apaga o reinicia un servicio"),
    ("servicio inicio {SERV} (automatico|manual|deshabilitado)", "cambiar", "cómo arranca un servicio"),
    ("red (activar|desactivar) {IF}", "cambiar", "prende o apaga un adaptador de red (nombre como sale en 'red')"),
    ("red renovar", "cambiar", "pide IP nueva (ipconfig /renew)"), ("ipconfig /renew", "cambiar", "pide IP nueva"),
    ("red dns limpiar", "cambiar", "borra la memoria de DNS (ipconfig /flushdns)"), ("ipconfig /flushdns", "cambiar", "borra la memoria de DNS"),
    ("wifi conectar {PERFIL}", "cambiar", "conecta a una red Wi-Fi guardada"), ("wifi desconectar", "cambiar", "desconecta el Wi-Fi"),
    ("winget instalar {ID}", "cambiar", "instala un programa por su Id de winget"), ("winget install {ID}", "cambiar", "instala un programa"),
    ("winget actualizar {ID}", "cambiar", "actualiza un programa"), ("winget upgrade {ID}", "cambiar", "actualiza un programa"),
    ("dispositivo (activar|desactivar|reiniciar) {DEV}", "cambiar", "maneja un dispositivo por su id (lo da 'dispositivos')"),
    ("dispositivos buscar", "cambiar", "busca hardware nuevo (pnputil /scan-devices)"),
    ("energia plan {PLAN}", "cambiar", "plan de energía: equilibrado, alto o ahorro"),
    ("energia pantalla {MIN}", "cambiar", "minutos hasta apagar la pantalla (0 = nunca)"),
    ("energia suspender {MIN}", "cambiar", "minutos hasta suspender (0 = nunca)"),
    ("brillo {N}", "cambiar", "brillo de 0 a 100"), ("volumen {N}", "cambiar", "volumen de 0 a 100"),
]


def _tokens(dato):
    """Separa por espacios respetando comillas dobles. Devuelve None si hay comillas sin cerrar."""
    t, cur, dentro, hay = [], "", False, False
    for ch in dato.strip():
        if ch == '"':
            dentro, hay = not dentro, True
        elif ch.isspace() and not dentro:
            if cur or hay:
                t.append(cur)
            cur, hay = "", False
        else:
            cur += ch
    if dentro:
        return None
    if cur or hay:
        t.append(cur)
    return t


def _coincide(patron, toks):
    """Devuelve (datos, opciones) si los tokens cumplen el patrón; si no, None."""
    pp = patron.split()
    if len(pp) != len(toks):
        return None
    datos, ops = {}, []
    for p, t in zip(pp, toks):
        if p.startswith("{"):
            k = p.strip("{}")
            if not re.fullmatch(_PH[k], t):
                return None
            datos[k] = t
        elif p.startswith("("):
            if t.lower() not in p.strip("()").split("|"):
                return None
            ops.append(t.lower())
        elif p.lower() != t.lower():
            return None
    return datos, ops


def analizar(dato):
    """-> dict(tipo, patron, datos, ops, toks) o dict(error=...)"""
    d = (dato or "").strip()
    if not d:
        return {"error": "falta el comando"}
    if re.search(r"[|;<>`$%^\n\r]|&&|\$\(", d):
        return {"error": "sin shell: nada de |, ;, &&, >, %, $() ni redirecciones"}
    for rx, que in _PROHIBIDO:
        if re.search(rx, d, re.I):
            return {"error": f"PROHIBIDO: {que}. No busques otro camino.", "prohibido": True}
    toks = _tokens(d)
    if toks is None:
        return {"error": "comillas sin cerrar"}
    for patron, tipo, _ in COMANDOS:
        m = _coincide(patron, toks)
        if m:
            return {"tipo": tipo, "patron": patron, "datos": m[0], "ops": m[1], "toks": toks}
    return {"error": "ese comando no está en la lista de Windows permitidos (mirala con linux_comandos). Lo que no está en la lista queda prohibido"}


def lista_comandos():
    mir = [f"  {p}{' — ' + e if e else ''}" for p, t, e in COMANDOS if t == "mirar"]
    cam = [f"  {p} — {e}" for p, t, e in COMANDOS if t == "cambiar"]
    return ("SOLO MIRAN (libres):\n" + "\n".join(mir) + "\n\nCAMBIAN (piden permiso; punto de restauración + punto de retorno, verificación y vuelta atrás):\n"
            + "\n".join(cam) + "\n\nPROHIBIDO: formatear, discos y particiones, arranque, antivirus y firewall, borrar o mover archivos, registro, "
            "otras terminales, usuarios, apagar, desinstalar, mostrar claves de Wi-Fi.\nDatos: {SERV} nombre corto del servicio, {IF} adaptador entre comillas "
            "si tiene espacios, {DEV} id del dispositivo, {ID} Id de winget, {N} 0-100, {MIN} minutos.")


# ---------------------------------------------------------------- mirar
_ALIAS_PS = {"equipo": ("equipo",), "dispositivos": ("dispositivos",), "dispositivos todos": ("dispositivos", "todos"), "drivers": ("drivers",),
             "servicios": ("servicios",), "servicios todos": ("servicios", "todos"), "programas": ("programas",), "inicio": ("inicio",),
             "eventos": ("eventos",), "eventos aplicacion": ("eventos", "aplicacion"), "procesos": ("procesos",), "red": ("red",),
             "admin": ("admin",), "puntos": ("puntos",)}


def mirar(a):
    p, dt = a["patron"], a["datos"]
    if p in _ALIAS_PS:
        n, *par = _ALIAS_PS[p]
        return _ps(n, *par)
    if p == "servicio {SERV}":
        return _ps("servicio", dt["SERV"])
    if p == "wifi":
        return _correr(["netsh", "wlan", "show", "interfaces"])
    if p == "wifi redes":
        return _correr(["netsh", "wlan", "show", "networks", "mode=bssid"])
    if p == "wifi perfiles":
        return _correr(["netsh", "wlan", "show", "profiles"])
    if p == "energia":
        rc, a1 = _correr(["powercfg", "/list"])
        return rc, a1
    if p == "brillo":
        rc, o = _ps("brillo")
        return rc, (f"brillo: {o.strip()}%" if rc == 0 else o)
    if p == "volumen":
        rc, o = _ps("volumen")
        if rc == 0 and "|" in o:
            v, m = o.strip().split("|", 1)
            return 0, f"volumen: {v}%{' (silenciado)' if m == 'si' else ''}"
        return rc, o
    if p == "actualizaciones":
        return _correr(["winget", "upgrade", "--accept-source-agreements", "--disable-interactivity"], 120)
    if p.startswith("winget"):
        return _correr(a["toks"] + ["--accept-source-agreements", "--disable-interactivity"], 120)
    if p.startswith(("ping", "tracert")):
        return _correr(a["toks"], 100)
    return _correr(a["toks"], 90)


# ---------------------------------------------------------------- cambiar: cada cambio sabe leer su estado, aplicarse, verificarse y volver
def _ssid():
    rc, o = _correr(["netsh", "wlan", "show", "interfaces"])
    m = re.search(r"^\s*SSID\s*:\s*(.+?)\s*$", o, re.M)
    return m.group(1) if m else ""


def _hay_ip():
    rc, o = _ps("red_propia")
    return rc == 0 and bool(re.search(r"^\d+\.\d+\.\d+\.\d+\|", o.strip(), re.M)) and "169.254." not in o


def _winget_version(wid):
    rc, o = _correr(["winget", "list", "--id", wid, "-e", "--accept-source-agreements", "--disable-interactivity"], 120)
    for linea in o.splitlines():
        t = linea.split()
        low = [x.lower() for x in t]
        if wid.lower() in low:
            i = low.index(wid.lower())
            return t[i + 1] if i + 1 < len(t) else "?"
    return ""


def _powercfg_seg(sub, ajuste):
    rc, o = _correr(["powercfg", "/q", "SCHEME_CURRENT", sub, ajuste])
    hx = re.findall(r":\s*0x([0-9a-fA-F]+)\s*$", o, re.M)
    if len(hx) >= 2:
        return int(hx[-2], 16), int(hx[-1], 16)
    return None


def _powercfg_poner(sub, ajuste, ac, dc):
    r1 = _correr(["powercfg", "/setacvalueindex", "SCHEME_CURRENT", sub, ajuste, str(ac)])
    r2 = _correr(["powercfg", "/setdcvalueindex", "SCHEME_CURRENT", sub, ajuste, str(dc)])
    r3 = _correr(["powercfg", "/setactive", "SCHEME_CURRENT"])
    rc = r1[0] or r2[0] or r3[0]
    return rc, (r1[1] + r2[1] + r3[1]).strip() or "OK"


def _plan_activo():
    rc, o = _correr(["powercfg", "/getactivescheme"])
    m = re.search(r"[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}", o)
    return m.group(0).lower() if m else ""


class Cambio:
    """Un cambio concreto. leer() -> estado (dict, JSON); aplicar() -> (rc, txt); ok(antes, ahora) -> bool; volver(antes) -> (rc, txt)."""
    admin = False
    deshacible = True

    def __init__(self, a):
        self.a, self.dt, self.ops = a, a["datos"], a["ops"]

    def que(self):
        return " ".join(self.a["toks"])

    def explicar(self):
        return ""

    def chequeo(self):
        if self.admin and not es_admin():
            return ("Necesito permisos de administrador para esto: cerrá el banco y abrí iniciar-admin.cmd "
                    "(Windows te pregunta una vez). Sin eso no lo intento.")
        return ""

    def leer(self):
        return {}

    def ok(self, antes, ahora):
        return True

    def volver(self, antes):
        return 1, "este cambio no tiene vuelta atrás automática"


class CServicio(Cambio):
    admin = True

    def __init__(self, a):
        super().__init__(a)
        self.deshacible = self.ops[-1] != "reiniciar"       # reiniciar deja todo como estaba

    def chequeo(self):
        n = self.dt["SERV"].lower()
        op = self.ops[-1]
        if n in SERV_PROHIBIDOS and not (n in SERV_SOLO_REINICIAR and op == "reiniciar"):
            return f"PROHIBIDO: «{self.dt['SERV']}» es un servicio de seguridad o del núcleo de Windows. No busques otro camino."
        if n in SERV_SOLO_REINICIAR and op != "reiniciar":
            return f"PROHIBIDO: «{self.dt['SERV']}» solo se puede reiniciar."
        return super().chequeo()

    def leer(self):
        rc, o = _ps("servicio_estado", self.dt["SERV"])
        if rc or "|" not in o:
            return {"error": o.strip()[:200]}
        st, ini, nombre = (o.strip().split("|") + ["", ""])[:3]
        return {"estado": st, "inicio": ini, "nombre": nombre}

    def explicar(self):
        return "Para volver: dejo el servicio como estaba (encendido/apagado y forma de inicio)."

    def aplicar(self):
        return _ps("servicio_cambiar", self.dt["SERV"], self.ops[-1], tiempo=120)

    def ok(self, antes, ahora):
        op = self.ops[-1]
        if "error" in ahora:
            return False
        return {"iniciar": ahora["estado"] == "Running", "reiniciar": ahora["estado"] == "Running", "detener": ahora["estado"] == "Stopped",
                "automatico": ahora["inicio"] == "Automatic", "manual": ahora["inicio"] == "Manual",
                "deshabilitado": ahora["inicio"] == "Disabled"}[op]

    def volver(self, antes):
        if "error" in antes:
            return 1, "no había estado guardado"
        ini = {"Automatic": "automatico", "Manual": "manual", "Disabled": "deshabilitado"}.get(antes["inicio"])
        txt, rc = "", 0
        if ini:
            r = _ps("servicio_cambiar", self.dt["SERV"], ini, tiempo=120)
            rc, txt = rc or r[0], txt + r[1]
        if self.ops[-1] != "reiniciar":
            r = _ps("servicio_cambiar", self.dt["SERV"], "iniciar" if antes["estado"] == "Running" else "detener", tiempo=120)
            rc, txt = rc or r[0], txt + r[1]
        return rc, txt.strip() or "OK"


class CAdaptador(Cambio):
    admin = True

    def leer(self):
        rc, o = _ps("adaptador_estado", self.dt["IF"])
        if rc or "|" not in o:
            return {"error": o.strip()[:200]}
        adm, st, desc = (o.strip().split("|") + ["", ""])[:3]
        return {"admin": adm, "estado": st, "desc": desc}

    def explicar(self):
        return ("OJO: si es la conexión que usa la IA externa, se corta hasta que la vuelvas a prender. " if self.ops[0] == "desactivar" else "") + \
            "Para volver: lo dejo prendido o apagado como estaba."

    def aplicar(self):
        return _ps("adaptador_cambiar", self.dt["IF"], self.ops[0], tiempo=60)

    def ok(self, antes, ahora):
        return "error" not in ahora and ahora["admin"] == ("Up" if self.ops[0] == "activar" else "Down")

    def volver(self, antes):
        if "error" in antes:
            return 1, "no había estado guardado"
        return _ps("adaptador_cambiar", self.dt["IF"], "activar" if antes["admin"] == "Up" else "desactivar", tiempo=60)


class CRenovar(Cambio):
    admin = False
    deshacible = False

    def explicar(self):
        return "No cambia la configuración: solo pide IP nueva al router (puede cortar la red unos segundos)."

    def aplicar(self):
        return _correr(["ipconfig", "/renew"], 90)

    def ok(self, antes, ahora):
        return _hay_ip()


class CDns(Cambio):
    deshacible = False

    def explicar(self):
        return "No cambia la configuración: borra la memoria de nombres de internet (se vuelve a llenar sola)."

    def aplicar(self):
        return _correr(["ipconfig", "/flushdns"])


class CWifi(Cambio):
    def leer(self):
        return {"ssid": _ssid()}

    def explicar(self):
        return "Solo redes ya guardadas (sin claves). Para volver: me reconecto a la red de antes."

    def aplicar(self):
        if self.a["patron"] == "wifi desconectar":
            return _correr(["netsh", "wlan", "disconnect"])
        return _correr(["netsh", "wlan", "connect", "name=" + self.dt["PERFIL"]])

    def ok(self, antes, ahora):
        for _ in range(8):
            s = _ssid()
            if self.a["patron"] == "wifi desconectar":
                if not s:
                    return True
            elif s.lower() == self.dt["PERFIL"].lower():
                return True
            time.sleep(1.5)
        return False

    def volver(self, antes):
        if antes.get("ssid"):
            return _correr(["netsh", "wlan", "connect", "name=" + antes["ssid"]])
        return _correr(["netsh", "wlan", "disconnect"])


class CWinget(Cambio):
    def __init__(self, a):
        super().__init__(a)
        self.instalar = a["toks"][1].lower() in ("instalar", "install")

    def leer(self):
        return {"version": _winget_version(self.dt["ID"])}

    def explicar(self):
        return ("Acepta las condiciones del paquete y de la fuente de winget. " +
                ("Para volver: lo desinstalo (solo si no estaba antes)." if self.instalar else
                 "Para volver: intento reinstalar la versión de antes (no todos los programas lo permiten)."))

    def chequeo(self):
        if not shutil.which("winget") and ES_WIN:
            return "No está winget en este Windows (viene con «Instalador de aplicación» de la Microsoft Store)."
        return ""

    def aplicar(self):
        verbo = "install" if self.instalar else "upgrade"
        return _correr(["winget", verbo, "--id", self.dt["ID"], "-e", "--silent", "--accept-package-agreements",
                        "--accept-source-agreements", "--disable-interactivity"], 1200)

    def ok(self, antes, ahora):
        if self.instalar:
            return bool(ahora["version"])
        return bool(ahora["version"]) and ahora["version"] != antes.get("version")

    def volver(self, antes):
        if self.instalar:
            if antes.get("version"):
                return 0, "ya estaba instalado antes: no lo saco"
            return _correr(["winget", "uninstall", "--id", self.dt["ID"], "-e", "--silent", "--disable-interactivity"], 900)
        if not antes.get("version"):
            return 1, "no sé qué versión había"
        return _correr(["winget", "install", "--id", self.dt["ID"], "-e", "--version", antes["version"], "--force", "--silent",
                        "--accept-package-agreements", "--accept-source-agreements", "--disable-interactivity"], 1200)


class CDispositivo(Cambio):
    admin = True

    def __init__(self, a):
        super().__init__(a)
        self.deshacible = self.ops[0] != "reiniciar"

    def leer(self):
        rc, o = _ps("dispositivo_estado", self.dt["DEV"])
        if rc or "|" not in o:
            return {"error": o.strip()[:200]}
        cod, clase, st, nombre = (o.strip().split("|") + ["", "", ""])[:4]
        return {"codigo": cod, "clase": clase, "estado": st, "nombre": nombre}

    def chequeo(self):
        c = super().chequeo()
        if c:
            return c
        e = self.leer()
        if "error" in e:
            return f"no encuentro ese dispositivo ({e['error'][:120]}). Mirá los ids con 'dispositivos'"
        if e["clase"].lower() in CLASES_PROHIBIDAS and self.ops[0] != "activar":
            return f"PROHIBIDO: «{e['nombre']}» es de la clase {e['clase']} (disco, teclado, mouse, pantalla o placa base): no se desactiva."
        return ""

    def explicar(self):
        return "Para volver: lo dejo activado o desactivado como estaba."

    def aplicar(self):
        return _ps("dispositivo_cambiar", self.dt["DEV"], self.ops[0], tiempo=90)

    def ok(self, antes, ahora):
        if "error" in ahora:
            return False
        if self.ops[0] == "desactivar":
            return ahora["codigo"] == "22"
        return ahora["codigo"] != "22"

    def volver(self, antes):
        if "error" in antes:
            return 1, "no había estado guardado"
        return _ps("dispositivo_cambiar", self.dt["DEV"], "desactivar" if antes["codigo"] == "22" else "activar", tiempo=90)


class CBuscarHw(Cambio):
    admin = True
    deshacible = False

    def explicar(self):
        return "No cambia la configuración: Windows busca hardware nuevo y le pone driver si lo tiene."

    def aplicar(self):
        return _correr(["pnputil", "/scan-devices"], 120)


class CPlan(Cambio):
    def guid(self):
        p = self.dt["PLAN"].lower()
        return PLANES.get(p, p)

    def leer(self):
        return {"plan": _plan_activo()}

    def explicar(self):
        return "Para volver: activo el plan de energía de antes."

    def aplicar(self):
        return _correr(["powercfg", "/setactive", self.guid()])

    def ok(self, antes, ahora):
        return ahora["plan"] == self.guid()

    def volver(self, antes):
        return _correr(["powercfg", "/setactive", antes["plan"]]) if antes.get("plan") else (1, "no sé qué plan había")


class CEnergiaTiempo(Cambio):
    def ajuste(self):
        return ("SUB_VIDEO", "VIDEOIDLE") if self.a["toks"][1].lower() == "pantalla" else ("SUB_SLEEP", "STANDBYIDLE")

    def leer(self):
        v = _powercfg_seg(*self.ajuste())
        return {"ac": v[0], "dc": v[1]} if v else {"error": "no pude leer el ajuste"}

    def explicar(self):
        return "Vale enchufado y con batería. Para volver: dejo los minutos de antes."

    def aplicar(self):
        s = int(self.dt["MIN"]) * 60
        return _powercfg_poner(*self.ajuste(), s, s)

    def ok(self, antes, ahora):
        s = int(self.dt["MIN"]) * 60
        return "error" not in ahora and ahora["ac"] == s and ahora["dc"] == s

    def volver(self, antes):
        if "error" in antes:
            return 1, "no había estado guardado"
        return _powercfg_poner(*self.ajuste(), antes["ac"], antes["dc"])


class CBrillo(Cambio):
    def chequeo(self):
        return "" if 0 <= int(self.dt["N"]) <= 100 else "el brillo va de 0 a 100"

    def leer(self):
        rc, o = _ps("brillo")
        return {"brillo": int(o.strip())} if rc == 0 and o.strip().isdigit() else {"error": o.strip()[:200]}

    def explicar(self):
        return "Para volver: dejo el brillo de antes."

    def aplicar(self):
        return _ps("brillo", self.dt["N"])

    def ok(self, antes, ahora):
        return "error" not in ahora and abs(ahora["brillo"] - int(self.dt["N"])) <= 2

    def volver(self, antes):
        return _ps("brillo", antes["brillo"]) if "brillo" in antes else (1, "no había brillo guardado")


class CVolumen(Cambio):
    def chequeo(self):
        return "" if 0 <= int(self.dt["N"]) <= 100 else "el volumen va de 0 a 100"

    def leer(self):
        rc, o = _ps("volumen")
        if rc == 0 and "|" in o:
            v, m = o.strip().split("|", 1)
            return {"volumen": int(v), "mudo": m}
        return {"error": o.strip()[:200]}

    def explicar(self):
        return "Si estaba silenciado y el número es mayor a 0, le saco el silencio. Para volver: dejo el volumen de antes."

    def aplicar(self):
        n = int(self.dt["N"])
        return _ps("volumen", n, "no" if n > 0 else "")

    def ok(self, antes, ahora):
        return "error" not in ahora and abs(ahora["volumen"] - int(self.dt["N"])) <= 2

    def volver(self, antes):
        return _ps("volumen", antes["volumen"], antes["mudo"]) if "volumen" in antes else (1, "no había volumen guardado")


def _cambio(a):
    p = a["patron"]
    if p.startswith("servicio"):
        return CServicio(a)
    if p.startswith("red (activar"):
        return CAdaptador(a)
    if p in ("red renovar", "ipconfig /renew"):
        return CRenovar(a)
    if p in ("red dns limpiar", "ipconfig /flushdns"):
        return CDns(a)
    if p.startswith("wifi"):
        return CWifi(a)
    if p.startswith("winget"):
        return CWinget(a)
    if p.startswith("dispositivo ("):
        return CDispositivo(a)
    if p == "dispositivos buscar":
        return CBuscarHw(a)
    if p.startswith("energia plan"):
        return CPlan(a)
    if p.startswith("energia"):
        return CEnergiaTiempo(a)
    if p.startswith("brillo"):
        return CBrillo(a)
    if p.startswith("volumen"):
        return CVolumen(a)
    raise ValueError("cambio sin manejador: " + p)


# ---------------------------------------------------------------- registro de cambios (puntos de retorno)
def _cambios_ruta():
    return os.path.join(RAIZ, "cambios", "cambios.json")


def _cambios():
    try:
        with open(_cambios_ruta(), encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError):
        return []


def _guardar_cambios(lst):
    p = _cambios_ruta()
    with open(p + ".tmp", "w", encoding="utf-8") as f:
        json.dump(lst, f, ensure_ascii=False, indent=1)
    os.replace(p + ".tmp", p)


def cambiar(a, motivo=""):
    """Hace un cambio con punto de retorno, verificación y vuelta atrás automática. -> (rc, informe)"""
    c = _cambio(a)
    chq = c.chequeo()
    if chq:
        return 1, chq
    antes = c.leer()
    if c.deshacible and "error" in antes:
        return 1, f"No pude leer el estado actual ({antes['error']}): sin punto de retorno no cambio nada."
    lst = _cambios()
    cid = (max((x["id"] for x in lst), default=0)) + 1
    reg = {"id": cid, "fecha": f"{datetime.now():%Y-%m-%d %H:%M:%S}", "comando": c.que(), "antes": antes, "estado": "empezado",
           "deshacible": c.deshacible}
    lst.append(reg)
    _guardar_cambios(lst)                                # el punto de retorno queda escrito ANTES de tocar nada
    punto = punto_restauracion(c.que()) if c.deshacible or c.admin else ""
    rc, out = c.aplicar()
    ahora = c.leer()
    cumplido = rc == 0 and c.ok(antes, ahora)
    inf = [f"cambio {cid}: {c.que()}"] + ([punto] if punto else []) + [f"salida: {out.strip()[:600] or '(nada)'}"]
    if cumplido:
        reg.update(estado="hecho", despues=ahora)
        inf.append(f"verificado: se cumplió. Antes: {json.dumps(antes, ensure_ascii=False)} · ahora: {json.dumps(ahora, ensure_ascii=False)}")
        if c.deshacible:
            inf.append(f"se puede deshacer con: deshacer {cid}")
        _reg("cambio", f"{cid} {c.que()} ok")
    else:
        reg.update(estado="vuelto_atras" if c.deshacible else "fallo", despues=ahora)
        inf.append("verificado: NO se cumplió.")
        if c.deshacible:
            rv, ov = c.volver(antes)
            fin = c.leer()
            inf.append(f"volví atrás solo: {'OK' if rv == 0 else 'falló: ' + ov.strip()[:300]} · quedó: {json.dumps(fin, ensure_ascii=False)}")
        _reg("cambio_fallido", f"{cid} {c.que()}")
    _guardar_cambios(lst)
    return (0 if cumplido else 1), "\n".join(inf)


def deshacer(dato=""):
    lst = _cambios()
    hechos = [x for x in lst if x["estado"] == "hecho" and x.get("deshacible")]
    if not hechos:
        return 1, "No hay cambios para deshacer."
    if dato.strip():
        if not dato.strip().isdigit():
            return 1, "el dato es el número de cambio (de linux_cambios) o vacío para el último"
        reg = next((x for x in hechos if x["id"] == int(dato)), None)
        if not reg:
            return 1, f"El cambio {dato} no existe, ya se deshizo o no se puede deshacer."
    else:
        reg = hechos[-1]
    a = analizar(reg["comando"])
    if "error" in a:
        return 1, "No puedo rearmar ese cambio: " + a["error"]
    c = _cambio(a)
    if c.admin and not es_admin():
        return 1, c.chequeo()
    rc, out = c.volver(reg["antes"])
    fin = c.leer()
    igual = all(fin.get(k) == v for k, v in reg["antes"].items() if k not in ("nombre", "desc", "estado") or isinstance(c, CServicio))
    if rc == 0 and igual:
        reg["estado"] = "deshecho"
        _guardar_cambios(lst)
        _reg("deshacer", f"{reg['id']} {reg['comando']}")
        return 0, f"Deshice el cambio {reg['id']} ({reg['comando']}). Quedó como antes: {json.dumps(fin, ensure_ascii=False)}"
    _reg("deshacer_fallo", f"{reg['id']} {reg['comando']}")
    return 1, f"No pude dejarlo como antes ({out.strip()[:300]}). Estado ahora: {json.dumps(fin, ensure_ascii=False)}"


def listar_cambios():
    lst = _cambios()
    if not lst:
        return "(ningún cambio)"
    nom = {"hecho": "hecho · se puede deshacer", "deshecho": "deshecho", "vuelto_atras": "no se cumplió · volví atrás", "fallo": "falló",
           "empezado": "cortado a mitad (revisar)"}
    return "\n".join(f"{x['id']}. {x['fecha']} · {x['comando']} · "
                     f"{nom.get(x['estado'], x['estado']) if x.get('deshacible') or x['estado'] != 'hecho' else 'hecho · sin vuelta atrás (no cambia configuración)'}"
                     for x in lst[-30:])


# ---------------------------------------------------------------- red propia (solo mirar)
PUERTOS = {21: "FTP", 22: "SSH", 23: "Telnet", 25: "SMTP", 53: "DNS", 80: "web", 110: "POP3", 135: "RPC de Windows", 139: "NetBIOS",
           143: "IMAP", 443: "web segura", 445: "carpetas compartidas (SMB)", 515: "impresora (LPD)", 548: "AFP (Mac)", 554: "cámara (RTSP)",
           631: "impresora (IPP)", 1883: "MQTT (domótica)", 1900: "UPnP", 3306: "MySQL", 3389: "escritorio remoto", 5000: "web/UPnP",
           5357: "WSD (Windows)", 5900: "VNC", 7547: "TR-069 (router)", 8000: "web alternativa", 8080: "web alternativa",
           8443: "web segura alternativa", 9100: "impresora (RAW)"}
NOTAS = {23: "Telnet viaja sin cifrar: conviene apagarlo.", 21: "FTP viaja sin cifrar.", 3389: "Escritorio remoto abierto: que tenga clave fuerte.",
         5900: "VNC abierto: revisar que pida clave.", 445: "Carpetas compartidas: revisar qué se comparte.",
         7547: "Administración remota del proveedor (TR-069).", 1883: "MQTT sin clave deja manejar equipos de domótica."}
_SONDEO = (80, 443, 445, 22, 139, 3389, 8080, 554, 9100)


def _red_propia():
    """-> (ip_interface, puerta, nombre_interfaz) o (None, motivo, '')"""
    prueba = os.environ.get("OCTO_RED_PRUEBA")
    if prueba:
        return ipaddress.ip_interface(prueba), "", "prueba"
    if ES_WIN or os.environ.get("OCTO_WIN") == "1":
        rc, o = _ps("red_propia")
        for linea in o.strip().splitlines():
            p = linea.strip().split("|")
            if len(p) >= 4 and re.fullmatch(r"\d+\.\d+\.\d+\.\d+", p[0]) and p[1].isdigit():
                return ipaddress.ip_interface(f"{p[0]}/{p[1]}"), p[2], p[3]
        return None, "no encontré una conexión con puerta de enlace", ""
    rc, o = _correr(["ip", "-o", "-4", "addr", "show", "scope", "global"])
    m = re.search(r"^\d+:\s+(\S+)\s+inet\s+(\d+\.\d+\.\d+\.\d+/\d+)", o, re.M)
    if not m:
        return None, "no encontré una conexión", ""
    rc, r = _correr(["ip", "route", "show", "default"])
    g = re.search(r"via\s+(\S+)", r)
    return ipaddress.ip_interface(m.group(2)), g.group(1) if g else "", m.group(1)


def _ping(ip):
    argv = ["ping", "-n", "1", "-w", "600", ip] if ES_WIN else ["ping", "-c", "1", "-W", "1", ip]
    rc, o = _correr(argv, 5)
    return rc == 0 and ("TTL=" in o.upper() or not ES_WIN)


def _tcp(ip, puerto, espera=0.35):
    try:
        with socket.create_connection((ip, puerto), timeout=espera):
            return True
    except OSError:
        return False


def _vecinos():
    """IP -> MAC de la tabla ARP (lo que el equipo ya vio)."""
    r = {}
    if ES_WIN or os.environ.get("OCTO_WIN") == "1":
        rc, o = _correr(["arp", "-a"])
        for ip, mac in re.findall(r"(\d+\.\d+\.\d+\.\d+)\s+([0-9a-fA-F]{2}(?:-[0-9a-fA-F]{2}){5})", o):
            r[ip] = mac.lower().replace("-", ":")
    else:
        rc, o = _correr(["ip", "neigh"])
        for ip, mac in re.findall(r"(\d+\.\d+\.\d+\.\d+)\s.*lladdr\s+([0-9a-f:]{17})", o):
            r[ip] = mac
    return r


def escanear_red():
    ifc, puerta, nomif = _red_propia()
    if ifc is None:
        return 1, f"No escaneo: {puerta}."
    ip = ifc.ip
    prueba = bool(os.environ.get("OCTO_RED_PRUEBA"))
    if ip.is_link_local or (ip.is_loopback and not prueba) or not ip.is_private:
        return 1, f"No escaneo: {ip} no es una red privada propia (solo se escanea la red de la casa u oficina)."
    red = ifc.network
    nota = ""
    if red.prefixlen < 24:
        red = ipaddress.ip_network(f"{ip}/24", strict=False)
        nota = f" (la red es /{ifc.network.prefixlen}: escaneo solo la parte /24 de este equipo)"
    hosts = [str(h) for h in red.hosts()][:254]
    t0 = time.time()
    _reg("escaneo_inicio", f"{red} desde {ip}")
    vivos = set()

    def probar(h):
        if _ping(h) or any(_tcp(h, p, 0.3) for p in _SONDEO):
            return h
        return None
    with cf.ThreadPoolExecutor(64) as ex:
        for h in ex.map(probar, hosts):
            if h:
                vivos.add(h)
    vec = _vecinos()
    vivos |= {h for h in vec if ipaddress.ip_address(h) in red and h != str(red.broadcast_address)}
    vivos.add(str(ip))

    def detalle(h):
        try:
            socket.setdefaulttimeout(2)
            nombre = socket.gethostbyaddr(h)[0]
        except OSError:
            nombre = ""
        finally:
            socket.setdefaulttimeout(None)
        abiertos = [p for p in PUERTOS if _tcp(h, p, 0.4)]
        return h, nombre, abiertos
    filas = []
    with cf.ThreadPoolExecutor(32) as ex:
        for h, nombre, abiertos in ex.map(detalle, sorted(vivos, key=lambda x: ipaddress.ip_address(x))):
            filas.append((h, nombre, abiertos))
    lin = [f"Red propia {red}{nota} · interfaz {nomif} · este equipo {ip}" + (f" · router {puerta}" if puerta else ""),
           f"{len(filas)} equipos encontrados en {time.time() - t0:.0f} s (solo se miró, no se tocó nada):"]
    avisos = []
    for h, nombre, abiertos in filas:
        quien = " (este equipo)" if h == str(ip) else " (router)" if h == puerta else ""
        lin.append(f"· {h}{quien}{' · ' + nombre if nombre else ''}{' · MAC ' + vec[h] if h in vec else ''}")
        lin.append("    puertos abiertos: " + (", ".join(f"{p} {PUERTOS[p]}" for p in abiertos) if abiertos else "ninguno de los comunes"))
        avisos += [f"{h}: {NOTAS[p]}" for p in abiertos if p in NOTAS]
    if avisos:
        lin.append("Para revisar:")
        lin += [f"  - {x}" for x in avisos]
    if ES_WIN or os.environ.get("OCTO_WIN") == "1":
        rc, w = _correr(["netsh", "wlan", "show", "interfaces"])
        if rc == 0 and w.strip():
            util = [l.strip() for l in w.splitlines() if re.match(r"\s*(SSID|Se.al|Signal|Autenticaci|Authentication|Cifrado|Cipher|Canal|Channel|Tipo de radio|Radio type|Estado|State)\b", l)]
            if util:
                lin.append("Wi-Fi propio: " + " · ".join(util))
    informe = "\n".join(lin)
    os.makedirs(os.path.join(RAIZ, "Programas"), exist_ok=True)
    with open(os.path.join(RAIZ, "Programas", "informe_red.txt"), "w", encoding="utf-8") as f:
        f.write(f"OCTOPUS · informe de red · {datetime.now():%Y-%m-%d %H:%M}\n{informe}\n")
    with open(os.path.join(RAIZ, "red", "escaneos.log"), "a", encoding="utf-8") as f:
        f.write(f"{datetime.now():%Y-%m-%d %H:%M:%S}\t{red}\t{ip}\t{len(filas)} equipos\t" +
                ",".join(f"{h}:{'/'.join(map(str, a))}" for h, _, a in filas) + "\n")
    _reg("escaneo", f"{red} {len(filas)} equipos")
    return 0, informe + "\nInforme guardado en OCTOPUS\\Programas\\informe_red.txt"


# ---------------------------------------------------------------- entrada desde el banco
def chequeo(accion, dato):
    """Antes de pedir permiso: '' si se puede intentar, o el motivo del rechazo."""
    if accion in ("linux_ver", "linux_cambiar"):
        a = analizar(dato)
        if "error" in a:
            return a["error"]
        if accion == "linux_ver" and a["tipo"] == "cambiar":
            return "ese comando cambia el sistema: va con linux_cambiar (pide permiso)"
        if a["tipo"] == "cambiar":
            return _cambio(a).chequeo()
    return ""


def explicar(dato):
    """Texto extra para la tarjeta de permiso de linux_cambiar."""
    a = analizar(dato)
    if "error" in a or a["tipo"] != "cambiar":
        return ""
    c = _cambio(a)
    return (c.explicar() + (" Antes hago punto de restauración de Windows (si se puede) y guardo cómo estaba; después verifico y, si no se cumplió, "
                            "vuelvo atrás solo." if c.deshacible else "")).strip()


def ejecutar(accion, dato):
    dato = (dato or "").strip()
    if accion == "linux_diagnostico":
        rc, o = _ps("diagnostico", tiempo=120)
        return 0 if o.strip() else rc, o.strip() or "No pude armar el diagnóstico."
    if accion == "linux_comandos":
        return 0, lista_comandos()
    if accion == "linux_cambios":
        return 0, listar_cambios()
    if accion == "linux_deshacer":
        return deshacer(dato)
    if accion == "escanear_red":
        return escanear_red()
    if accion in ("linux_ver", "linux_cambiar"):
        a = analizar(dato)
        if "error" in a:
            return 1, a["error"]
        if a["tipo"] == "mirar":
            return mirar(a)
        if accion == "linux_ver":
            return 1, "ese comando cambia el sistema: va con linux_cambiar (pide permiso)"
        return cambiar(a)
    return 1, "acción desconocida para Windows"
