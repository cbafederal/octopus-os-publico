# OCTOPUS · servidor de IA para la HP (i5, 24 GB, RTX 3050 6 GB). Lo abre servidor-ia.cmd como administrador.
# Baja UNA vez llama.cpp (CUDA, o Vulkan si no hay NVIDIA) y Qwen2.5-Coder-7B-Instruct Q4_K_M, comprueba las huellas,
# abre el puerto SOLO para la red privada propia y escucha en la IP privada (nunca en 0.0.0.0), con clave.
$ErrorActionPreference = 'Stop'; $ProgressPreference = 'SilentlyContinue'
try { [Console]::OutputEncoding = [Text.Encoding]::UTF8 } catch {}
$D = Join-Path $PSScriptRoot 'servidor-ia'; New-Item -ItemType Directory -Force $D | Out-Null
$PUERTO = 8080
$MODELO = 'qwen2.5-coder-7b-instruct-q4_k_m.gguf'
$MODELO_URL = "https://huggingface.co/Qwen/Qwen2.5-Coder-7B-Instruct-GGUF/resolve/main/$MODELO"
$MODELO_SHA = '509287f78cb4d4cf6b3843734733b914b2c158e43e22a7f4bf5e963800894d3c'

function Huella($f) { (Get-FileHash -Algorithm SHA256 $f).Hash.ToLower() }
function Bajar($url, $dest, $sha) {
    if ((Test-Path $dest) -and (-not $sha -or (Huella $dest) -eq $sha)) { return }
    Write-Host "Bajando $(Split-Path $dest -Leaf)… (se hace una sola vez)"
    & curl.exe -L --fail --retry 5 -C - -o "$dest.part" $url
    if ($LASTEXITCODE -ne 0) { throw "no pude bajar $url" }
    if ($sha -and (Huella "$dest.part") -ne $sha) { Remove-Item "$dest.part"; throw "la copia de $(Split-Path $dest -Leaf) vino dañada (huella distinta): borrada, probá de nuevo" }
    Move-Item -Force "$dest.part" $dest
}

# 1) clave compartida con la PC con Windows (se crea una vez)
$fc = Join-Path $D 'clave.txt'
if (-not (Test-Path $fc)) {
    $abc = 'abcdefghijkmnpqrstuvwxyz23456789'.ToCharArray(); $r = [Security.Cryptography.RandomNumberGenerator]::Create(); $b = New-Object byte[] 20; $r.GetBytes($b)
    Set-Content -Encoding ascii $fc (-join ($b | ForEach-Object { $abc[$_ % $abc.Length] }))
}
$CLAVE = (Get-Content $fc -Raw).Trim()

# 2) llama.cpp para Windows (CUDA 12.4 con NVIDIA; si no, Vulkan)
$srv = Join-Path $D 'llama\llama-server.exe'
if (-not (Test-Path $srv)) {
    $nvidia = [bool](Get-CimInstance Win32_VideoController | Where-Object { $_.Name -match 'NVIDIA' })
    $patron = if ($nvidia) { '^llama-b\d+-bin-win-cuda-12\.4-x64\.zip$' } else { '^llama-b\d+-bin-win-vulkan-x64\.zip$' }
    $rels = Invoke-RestMethod -Headers @{ 'User-Agent' = 'OCTOPUS-servidor-ia' } 'https://api.github.com/repos/ggml-org/llama.cpp/releases?per_page=20'
    $rel = $rels | Where-Object { $_.assets.name -match $patron } | Select-Object -First 1
    if (-not $rel) { throw 'no encontré una versión de llama.cpp para Windows' }
    $zips = @($rel.assets | Where-Object { $_.name -match $patron })
    if ($nvidia) { $zips += $rel.assets | Where-Object { $_.name -eq 'cudart-llama-bin-win-cuda-12.4-x64.zip' } }
    foreach ($a in $zips) {
        $z = Join-Path $D $a.name; $sha = if ($a.digest -match '^sha256:(\w{64})$') { $Matches[1] } else { $null }
        Bajar $a.browser_download_url $z $sha
        Expand-Archive -Force $z (Join-Path $D 'llama')
    }
    if (-not (Test-Path $srv)) { $x = Get-ChildItem -Recurse (Join-Path $D 'llama') -Filter llama-server.exe | Select-Object -First 1; if ($x) { $srv = $x.FullName } else { throw 'el zip no trajo llama-server.exe' } }
    Write-Host "llama.cpp $($rel.tag_name) ($(if ($nvidia) { 'CUDA' } else { 'Vulkan' })) listo."
}

# 3) el modelo (4,7 GB)
$mod = Join-Path $D $MODELO
Bajar $MODELO_URL $mod $MODELO_SHA

# 4) IP privada de la red con salida (nunca 0.0.0.0)
$cfg = Get-NetIPConfiguration | Where-Object { $_.IPv4DefaultGateway -and $_.NetAdapter.Status -eq 'Up' } | Select-Object -First 1
$IP = ($cfg.IPv4Address | Select-Object -First 1).IPAddress
if (-not $IP -or $IP -notmatch '^(10\.|192\.168\.|172\.(1[6-9]|2\d|3[01])\.)') { throw "la HP no está en una red privada (IP: $IP): no abro nada" }
$perfil = (Get-NetConnectionProfile -InterfaceIndex $cfg.InterfaceIndex).NetworkCategory
if ($perfil -ne 'Private') {
    Write-Host "OJO: Windows tiene esta red como «$perfil». La regla del firewall vale solo para redes privadas:"
    Write-Host "     Configuración → Red e Internet → la red → Tipo de perfil: Privado. Después volvé a abrir esto."
}

# 5) firewall: solo la subred propia, solo perfil privado, solo este puerto
Get-NetFirewallRule -DisplayName 'OCTOPUS IA (red privada)' -ErrorAction SilentlyContinue | Remove-NetFirewallRule
New-NetFirewallRule -DisplayName 'OCTOPUS IA (red privada)' -Direction Inbound -Protocol TCP -LocalPort $PUERTO -RemoteAddress LocalSubnet -Profile Private -Action Allow -Program $srv | Out-Null

Write-Host ''
Write-Host '=============================================================='
Write-Host " OCTOPUS · IA de la HP escuchando en http://${IP}:$PUERTO"
Write-Host " En el banco de la PC con Windows escribí UNA vez:   hp clave $CLAVE"
Write-Host ' y después:   cerebro hp      (Groq queda de respaldo)'
Write-Host ' Cerrá esta ventana para apagar la IA.'
Write-Host '=============================================================='

# 6) llama-server: todo en la GPU; si no entra en los 6 GB, la mitad de las capas
$base = @('-m', $mod, '--host', $IP, '--port', $PUERTO, '--api-key', $CLAVE, '--alias', 'octopus-hp', '-c', '8192')
& $srv @base -ngl 99
if ($LASTEXITCODE -ne 0) { Write-Host 'No entró entero en la placa de video: pruebo con parte en la RAM…'; & $srv @base -ngl 18 }
