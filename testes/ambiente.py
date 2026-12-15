"""Ambiente de teste do OnALL OBS: OBS portátil isolado, servidores RTMP locais e
cliente obs-websocket. Nada aqui usa o perfil, as cenas ou as chaves do usuário."""
import base64, ctypes, ctypes.wintypes as w, json, os, pathlib, shutil, socket, struct, subprocess, time

RAIZ = pathlib.Path(__file__).resolve().parent.parent
OBS = RAIZ / "teste-obs"
CFG = OBS / "config" / "obs-studio"
SAIDA = RAIZ / "teste-obs" / "recebido"
FF = RAIZ / ".deps" / "deps" / "bin"
# OBS 33 já instalado ou compilado, copiado para um OBS portátil isolado (ONALL_OBS_ORIGEM troca a pasta).
ORIGEM = pathlib.Path(os.environ.get("ONALL_OBS_ORIGEM", r"D:\obs-studio"))
PORTA_WS = 14455
PORTA_PRINCIPAL = 19350


def proteger(texto):
    class Blob(ctypes.Structure):
        _fields_ = [("n", w.DWORD), ("p", ctypes.POINTER(ctypes.c_char))]
    dados = texto.encode()
    buf = ctypes.create_string_buffer(dados, len(dados))
    e, s = Blob(len(dados), buf), Blob()
    assert ctypes.windll.crypt32.CryptProtectData(ctypes.byref(e), None, None, None, None, 1, ctypes.byref(s))
    r = ctypes.string_at(s.p, s.n)
    ctypes.windll.kernel32.LocalFree(s.p)
    return base64.b64encode(r).decode()


def instalar_dll():
    shutil.rmtree(OBS / "plugins" / "multilive", ignore_errors=True)  # nome antigo do plugin
    alvo = OBS / "plugins" / "onall-obs"
    alvo.mkdir(parents=True, exist_ok=True)
    shutil.copy2(RAIZ / "build" / "Release" / "onall-obs.dll", alvo)


def apagar(pasta):
    """O Windows às vezes recusa apagar na hora ("Identificador inválido"); tenta de novo."""
    for vez in range(10):
        try:
            shutil.rmtree(pasta); return
        except FileNotFoundError:
            return
        except OSError:
            if vez == 9: raise
            time.sleep(0.5)


def preparar(destinos, encoder="nvenc"):
    """Recria a configuração do zero. Copia o programa do OBS só na primeira vez."""
    if not (OBS / "bin").exists():
        for pasta in ("bin", "core", "data"):
            shutil.copytree(ORIGEM / pasta, OBS / pasta)
        (OBS / "portable_mode.txt").write_text("")
    if CFG.exists():
        apagar(CFG)
    if SAIDA.exists():
        apagar(SAIDA)
    SAIDA.mkdir(parents=True)
    instalar_dll()
    perfil = CFG / "basic" / "profiles" / "Teste"
    perfil.mkdir(parents=True)
    (CFG / "global.ini").write_text(
        "[General]\nEnableAutoUpdates=false\nLastVersion=553648131\nMaxLogs=10\n", encoding="utf8")
    (CFG / "user.ini").write_text(
        "[General]\nFirstRun=true\nLanguage=pt-BR\nConfirmOnExit=false\n"
        "[Basic]\nProfile=Teste\nProfileDir=Teste\nSceneCollection=Teste\nSceneCollectionFile=Teste\n"
        "ConfigOnNewProfile=false\n[BasicWindow]\nWarnBeforeStartingStream=false\n", encoding="utf8")
    (perfil / "basic.ini").write_text(
        "[General]\nName=Teste\n[Output]\nMode=Simple\n"
        f"[SimpleOutput]\nFilePath={SAIDA.as_posix()}\nVBitrate=4000\nStreamEncoder={encoder}\n"
        "[Video]\nBaseCX=1920\nBaseCY=1080\nOutputCX=1920\nOutputCY=1080\nFPSCommon=60\n", encoding="utf8")
    (perfil / "service.json").write_text(json.dumps(
        {"type": "rtmp_custom", "settings": {"server": f"rtmp://127.0.0.1:{PORTA_PRINCIPAL}/live", "key": "principal"}}))
    (perfil / "onall.json").write_text(json.dumps({"versao": 1, "destinos": destinos}), encoding="utf8")
    ws = CFG / "plugin_config" / "obs-websocket"
    ws.mkdir(parents=True)
    (ws / "config.json").write_text(json.dumps(
        {"first_load": False, "server_enabled": True, "server_port": PORTA_WS, "auth_required": False,
         "alerts_enabled": False, "server_password": "x"}))


def destino(nome, porta, **extra):
    d = {"id": nome, "nome": nome, "plataforma": "outro", "servidor": f"rtmp://127.0.0.1:{porta}/live",
         "chave": proteger("chave-" + nome), "com_live": False, "vertical": False, "usar_principal": False,
         "encoder": "", "bitrate": 4000, "altura": 0, "bitrate_audio": 160, "faixa_audio": 1, "faixa_vod": 0}
    d.update(extra)
    return d


def midia_teste():
    arq = RAIZ / "teste-obs" / "teste.mp4"
    if not arq.exists():
        subprocess.run([FF / "ffmpeg.exe", "-v", "error", "-f", "lavfi", "-i", "testsrc2=s=1920x1080:r=60:d=20",
                        "-f", "lavfi", "-i", "sine=f=440:r=48000:d=20", "-c:v", "libx264", "-preset", "ultrafast",
                        "-pix_fmt", "yuv420p", "-c:a", "aac", "-af", "volume=-12dB", arq], check=True)
    return arq


def servidor(porta, nome, caminho="live"):
    """Servidor RTMP de uma conexão. Grava o que recebe, sem recodificar."""
    arq = SAIDA / f"{nome}.flv"
    log = open(SAIDA / f"{nome}.log", "wb")
    return subprocess.Popen([FF / "ffmpeg.exe", "-y", "-v", "info", "-listen", "1", "-i",
                             f"rtmp://127.0.0.1:{porta}/{caminho}", "-map", "0", "-c", "copy", arq],
                            stdin=subprocess.DEVNULL, stdout=log, stderr=log)


def analisar(arq):
    r = subprocess.run([FF / "ffprobe.exe", "-v", "error", "-count_packets", "-show_streams", "-show_format",
                        "-of", "json", arq], capture_output=True, text=True)
    if r.returncode or not r.stdout.strip():
        return None
    j = json.loads(r.stdout)
    v = next((s for s in j.get("streams", []) if s["codec_type"] == "video"), None)
    a = [s for s in j.get("streams", []) if s["codec_type"] == "audio"]
    vol = None
    if a:
        t = subprocess.run([FF / "ffmpeg.exe", "-v", "info", "-i", arq, "-map", "0:a:0", "-af", "volumedetect",
                            "-f", "null", "-"], capture_output=True, text=True).stderr
        vol = next((float(l.split("mean_volume:")[1].split()[0]) for l in t.splitlines() if "mean_volume:" in l), None)
    return {"video": v and f'{v["codec_name"]} {v["width"]}x{v["height"]}', "quadros": v and int(v["nb_read_packets"]),
            "audios": len(a), "volume_db": vol, "segundos": round(float(j["format"].get("duration", 0)), 1),
            "kbps": round(os.path.getsize(arq) * 8 / 1000 / max(float(j["format"].get("duration", 1)), .1))}


class Obs:
    """OBS de teste aberto, com cliente obs-websocket."""

    def __enter__(self):
        self.p = subprocess.Popen([OBS / "bin" / "64bit" / "obs64.exe", "--portable", "--multi",
                                   "--disable-missing-files-check"], cwd=OBS / "bin" / "64bit")
        self._conectar()
        return self

    def _conectar(self):
        for _ in range(120):
            assert self.p.poll() is None, f"OBS fechou sozinho (código {self.p.returncode})"
            try:
                self.s = socket.create_connection(("127.0.0.1", PORTA_WS), 2)
                break
            except OSError:
                time.sleep(.5)
        else:
            raise TimeoutError("obs-websocket não respondeu")
        self.s.settimeout(30)
        chave = base64.b64encode(os.urandom(16)).decode()
        self.s.sendall((f"GET / HTTP/1.1\r\nHost: 127.0.0.1:{PORTA_WS}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                        f"Sec-WebSocket-Key: {chave}\r\nSec-WebSocket-Version: 13\r\n"
                        "Sec-WebSocket-Protocol: obswebsocket.json\r\n\r\n").encode())
        cab = b""
        while b"\r\n\r\n" not in cab:
            cab += self.s.recv(1)
        assert b" 101 " in cab.split(b"\r\n")[0], cab
        self._ler()
        self._enviar({"op": 1, "d": {"rpcVersion": 1, "eventSubscriptions": 0}})
        self._ler()
        self.n = 0

    def _exato(self, n):
        b = b""
        while len(b) < n:
            p = self.s.recv(n - len(b))
            if not p:
                raise ConnectionError("conexão fechada")
            b += p
        return b

    def _ler(self):
        while True:
            a, b = self._exato(2)
            n = b & 127
            if n == 126:
                n, = struct.unpack("!H", self._exato(2))
            elif n == 127:
                n, = struct.unpack("!Q", self._exato(8))
            corpo = self._exato(n)
            if a & 15 == 1:
                return json.loads(corpo)
            if a & 15 == 8:
                raise ConnectionError(corpo)

    def _enviar(self, obj):
        d = json.dumps(obj).encode()
        m = os.urandom(4)
        cab = bytes([0x81]) + (bytes([0x80 | len(d)]) if len(d) < 126 else bytes([0xFE]) + struct.pack("!H", len(d)))
        self.s.sendall(cab + m + bytes(c ^ m[i % 4] for i, c in enumerate(d)))

    def pedir(self, tipo, **dados):
        self.n += 1
        for _ in range(60):
            self._enviar({"op": 6, "d": {"requestType": tipo, "requestId": str(self.n), "requestData": dados}})
            r = self._ler()["d"]
            if r["requestStatus"]["code"] != 207:  # 207 = OBS ainda carregando
                break
            time.sleep(.5)
        if not r["requestStatus"]["result"]:
            raise RuntimeError(f"{tipo}: {r['requestStatus']}")
        return r.get("responseData", {})

    def ml(self, pedido, **dados):
        return self.pedir("CallVendorRequest", vendorName="onall", requestType=pedido,
                          requestData=dados)["responseData"]

    def estados(self):
        return {p["id"]: p for p in self.ml("estado")["plataformas"]}

    def esperar(self, cond, limite=20, oque=""):
        fim = time.time() + limite
        while time.time() < fim:
            e = self.estados()
            if cond(e):
                return e
            time.sleep(.25)
        raise TimeoutError(f"{oque}: {json.dumps(self.estados(), ensure_ascii=False)}")

    def fechar(self):
        """Fecha pela janela, como o usuário faria, e devolve o código de saída."""
        # Sem encerrar o websocket antes, o próprio OBS fica preso esperando o cliente.
        try:
            m = os.urandom(4)
            self.s.sendall(bytes([0x88, 0x82]) + m + bytes(c ^ m[i] for i, c in enumerate(b"\x03\xe8")))
            self.s.settimeout(3)
            while self.s.recv(4096):
                pass
        except OSError:
            pass
        self.s.close()
        time.sleep(.5)
        subprocess.run(["taskkill", "/PID", str(self.p.pid)], capture_output=True)
        try:
            return self.p.wait(30)
        except subprocess.TimeoutExpired:
            return "travou"

    def __exit__(self, *_):
        if self.p.poll() is None:
            self.fechar()
        if self.p.poll() is None:
            self.p.kill()
            self.p.wait(10)


def log_obs():
    return max((CFG / "logs").glob("*.txt"), key=os.path.getmtime).read_text(encoding="utf8", errors="replace")
