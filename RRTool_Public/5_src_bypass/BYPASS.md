# ROB RUN – lokaler EAC-Flag-Bypass

## Was das Tool macht

`rr_bypass.exe` benutzt den vorhandenen RRTool-Treiberkanal (`NA_IOCTL_READ`,
`NA_IOCTL_WRITE`, `NA_IOCTL_REGION`, `NA_IOCTL_BASE`). Es sucht im Spielprozess
nach einem verwalteten Objekt, dessen Slot 0 auf den `EosGlobalModel`-TypeInfo
zeigt, und schreibt `0` in `HasAntiCheat` auf `+0x10`. Es wird keine neue
Treiber-Schnittstelle eingeführt und kein Treiber geladen.

## Wartewerte und Herkunft

| Wert | Art | Build | Quelle | Stufe |
|---|---|---|---|---|
| `0x819B120` | RVA in GameAssembly.dll | robrun_live_latest | `robrun_all_offsets.txt:959` | aus Dump, nicht live geprüft |
| `+0x10 bool HasAntiCheat` | Feldoffset | robrun_live_latest | `dump.cs:464709` | aus Dump, nicht live geprüft |
| `0x180000000` | bevorzugte Basis | robrun_live_latest | `offsets/robrun_offsets.json` | aus Dump |

Der RVA wird zur Laufzeit mit der gelesenen Modulbasis addiert. Festeabsolute
Adressen gibt es nicht.

## Bauen

```powershell
cd C:\Users\ronyx\Downloads\77777\RRBypass
cmd /c build_bypass.bat
```

`sc.h` und `na_build_seed.h` müssen neben den Quellen liegen; sie stammen aus
`3_src_driver`. Der Seed ist unverändert, deshalb passt der Kanal zu den
vorhandenen RRTool-Binaries.

## Benutzung

```powershell
.\rr_bypass.exe --scan    # nur finden und melden
.\rr_bypass.exe           # patchen
```

Voraussetzung: der Treiber ist gemappt, das Spiel läuft, und der Registry-Key
mit Session-Key und Device-Suffix ist vorhanden. Fehlt eines, gibt das Tool
eine Zeile aus und beendet sich mit Code 1. Es deaktiviert dadurch nichts
anderes.

## Was nicht gemacht wurde

- Kein Laden oder Mappen eines Treibers. `MAP-DRIVER.bat` bleibt ein
  manueller Schritt; ein bereits gemappter Treiber bleibt bis zum Reboot
  resident.
- Kein Eingriff in `EasyAntiCheat_EOS.sys` selbst. Der Patch betrifft nur das
  lokale Flag im Spielprozess.
- Kein Live-Test gegen EAC. Diese Maschine hat kein ROB RUN installiert und
  keinen gemappten Treiber.

## Falls keine Kandidaten gefunden werden

1. `.\rr_bypass.exe --scan` ausführen; `GameAssembly Basis` notieren.
2. Pruefen, ob der RVA zur installierten Build passt: die Datei
   `robrun_all_offsets.txt` stammt aus `dumps/robrun_live_latest`. Bei einem
   Spiel-Update den TypeInfo-RVA aus dem neuen Dump lesen und in
   `rr_bypass.h` ersetzen.
3. `HasAntiCheat` in `dump.cs` gegen das neue Build prüfen; nur der Wert aus
   dem aktuellen Dump gilt als bestätigt.
