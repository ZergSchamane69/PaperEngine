# PaperEngine · Windows-Release-Hardening

Stand 29. November 2026. Geltungsbereich sind `PaperEngine.exe`, `PaperEngine.Manager.exe` und das Windows-x64-Portable-Paket. Die Freigabe erfolgt in drei Schritten.

1. **Jetzt das Portable-ZIP mit signierten EXEs vorbereiten.** Beide Anwendungen vor dem Packen mit demselben verifizierten Herausgeber signieren und zeitstempeln. ZIP und SHA-256-Prüfsumme über eine stabile HTTPS-Adresse veröffentlichen. ZIP ist hier ein Transportformat. Die Windows-Authenticode-Prüfung gilt den darin enthaltenen EXEs. Eine getrennte Archivsignatur wäre ein zusätzlicher Integritätsnachweis für Empfänger mit passendem Prüfwerkzeug. 
2. **Bei Bedarf einen signierten Installer hinzufügen.** Ein benutzerbezogener MSI- oder EXE-Installer lohnt sich für Startmenü, vorhersehbaren Upgradepfad und Deinstallation. Die beiden EXEs vor dem Paketbau signieren, danach das endgültige Installationsartefakt und jeden eigenständigen Bootstrapper signieren. Apply und Hintergrundstart bleiben Benutzeraktionen. Der Installer hat eine eigene Datei-Reputation und muss selbst getestet werden.
3. **MSIX für den Store in einem eigenen Pilot testen.** Windows prüft beim Sideload die Paketsignatur und die Vertrauenskette. Der `Publisher` im Manifest muss zur Zertifikatidentität passen. Für den Store übernimmt Microsoft nach Zertifizierung die Paketsignatur. Vor einer Umstellung die Win32-Vollvertrauensvariante auf Explorer-Anbindung, Start der Geschwisterdatei, Named Pipe, schreibgeschütztes Installationsverzeichnis, Benutzerdaten, Upgrade und Deinstallation prüfen. [Microsoft zu Signieroptionen](https://learn.microsoft.com/windows/apps/package-and-deploy/code-signing-options) · [MSIX-Signatur](https://learn.microsoft.com/en-us/windows/msix/package/signing-package-overview) · [MSIX-Win32-Runtime](https://learn.microsoft.com/en-us/windows/msix/msix-containerization-overview)

## Befund und Änderungen

Die geprüften Paare aus `release-050`, `portable-050` und `earth-050` waren Authenticode-unsigniert. In den Windows-Dateieigenschaften fehlten Produktname, Beschreibung, Datei- und Produktversion, Hersteller und ursprünglicher Dateiname. Das ausgelieferte v0.5.0-Portable-ZIP enthält das frühere Paar. Dieser Hardening-Build ist ein separates Prüfarbeitsstück. [Vorhandener Portable-Befund](../research/v0.5.0-portable.md)

Beide EXEs erhalten jetzt `VERSIONINFO` aus der CMake-Projektversion, einschließlich internem Namen und ursprünglichem Dateinamen. `CompanyName` wird für die signierte Ausgabe aus dem bestätigten Herausgeber gesetzt. Die Anzeige im Versionsblock ist eine Produktangabe. Die vertrauenswürdige Herausgeberidentität stammt aus Zertifikat und Kettenprüfung. ASLR und DEP waren bereits aktiv. Die extrahierten Manifeste deklarieren `asInvoker` mit `uiAccess=false`. Der MSVC-Build aktiviert zusätzlich Control Flow Guard bei Kompilierung und Linken. CFG ist eine Exploit-Mitigation. [Versionsressource](../../src/runtime/version.rc.in) · [Microsoft zu VERSIONINFO](https://learn.microsoft.com/en-us/windows/win32/menurc/versioninfo-resource)

| Beobachtung | Behandlung im Release |
|---|---|
| Die Wallpaper-Runtime wartet im Benutzerkontext und integriert eigene Fenster in den Explorer-Desktop über Progman und WorkerW. Dazu kommt eine spezielle Shell-Nachricht. | Legitime Funktion mit klarer Startaktion und sauberem Ende. Die Shell-Integration und den ohne Quellcodeänderung reproduzierbaren Bedienablauf bei einer Fehlklassifizierung beschreiben. Bei MSIX gezielt prüfen. |
| Manager und Runtime starten einander über den bekannten Pfad derselben Installation und tauschen Status und Konfiguration über eine lokale Pipe aus. | Beide Anwendungen signieren. Paar zusammen ausliefern. Integritätsprüfungen und lokale Zugriffskontrollen behalten. |
| Die portable Ausgabe nutzt statische MSVC-Laufzeit, native GPU-/Windows-APIs und ein ZIP mit fester Dateiliste. | Release-Paket ohne Trial-Installer, eingebettete Skripte, Packer, verschleierten Selbstentpacker oder Download-Stub bereitstellen. Im geprüften Release-Pfad gibt es keinen solchen Schritt. Die größere Portable-EXE erklärt sich durch statische Laufzeitbindung. |
| Ständig neue Binärdateien oder wechselnde Publisher-Identitäten erschweren konsistente Wiedererkennung. | Den geprüften, signierten Build einer Version unverändert verteilen und die veröffentlichte Prüfsumme dokumentieren. Einen Folge-Build als neue Version freigeben. |

Diese Muster sind Prüfansätze. Es lag keine konkrete Defender-Meldung vor, die einem einzelnen Muster zugeordnet werden konnte. Den bestehenden Programmablauf und die Sicherheitseinstellungen für den Test beibehalten.

## Authenticode und Zeitstempel

1. Einen dauerhaft zuordenbaren Herausgeber festlegen. Für externe Distribution ein öffentlich vertrauenswürdiges Code-Signing-Zertifikat eines Anbieters im Microsoft Trusted Root Program oder ein **Public Trust**-Profil von Azure Artifact Signing verwenden. RSA/SHA-256 ist eine konservative Wahl für breite Windows-Kompatibilität. Verfügbarkeit und Identitätsprüfung beim Anbieter klären. Den Schlüssel beim Anbieter im HSM oder im freigegebenen Hardware-Token halten. Nur der Release-Job bekommt Signierrechte. [Microsoft zu Smart App Control und Signaturen](https://learn.microsoft.com/en-us/windows/apps/develop/smart-app-control/code-signing-for-smart-app-control) · [Artifact Signing einrichten](https://learn.microsoft.com/en-us/azure/artifact-signing/how-to-signing-integrations)
2. Das veröffentlichbare Paar mit exakt dieser Identität bauen. `-Publisher` erwartet den einfachen Namen aus dem Signierzertifikat und übernimmt ihn in den Versionsblock. Im Zertifikatmodus wählt der Thumbprint gezielt ein Zertifikat aus `CurrentUser\My`. Die SHA-1-Darstellung des Thumbprints identifiziert das Zertifikat. Datei und Zeitstempel verwenden SHA-256. Im Cloud-Modus die x64-Dlib und die Anbieter-Metadaten auf dem Signierrechner bereitstellen und die Release-Authentifizierung für dieses Profil einrichten. Zugangsdaten und Anbietermetadaten gehören außerhalb des Pakets. [SignTool](https://learn.microsoft.com/en-us/windows/win32/seccrypto/signtool) · [Cloud-Konfiguration](https://learn.microsoft.com/en-us/azure/artifact-signing/how-to-signing-integrations)

```powershell
.\tools\package-portable.ps1

.\tools\package-portable.ps1 -CertificateThumbprint $Thumbprint `
    -Publisher $Publisher -TimestampUrl $Rfc3161Url -OutputDirectory $ReleaseDirectory

.\tools\package-portable.ps1 -SigningDlib $Dlib -SigningMetadata $MetadataJson `
    -Publisher $Publisher -TimestampUrl 'http://timestamp.acs.microsoft.com' `
    -OutputDirectory $ReleaseDirectory
```

Die erste Zeile erzeugt ausschließlich ein ausdrücklich als `Unsigned` benanntes Test-ZIP. Die beiden anderen Zeilen zeigen alternative signierte Builds. Der jeweilige Zertifikat- oder Cloud-Anbieter liefert die notwendigen Werte. Das Skript signiert Arbeitskopien und prüft beide EXEs vor dem Packen. Bestehende gleichnamige veröffentlichte Archive werden im signierten Pfad geschützt. [Paketskript](../../tools/package-portable.ps1) · [Signierskript](../../tools/sign-release.ps1)

3. RFC 3161 per `/tr` und `/td SHA256` nutzen. Nach dem Signieren `signtool verify /pa /all /v /tw` ausführen und zusätzlich einen gültigen Authenticode-Status, einen Zeitstempel und den erwarteten Signierer verlangen. Ein Zeitstempel belegt einen Signierzeitpunkt während der Zertifikatsgültigkeit. Er bleibt von späterer Sperrung und Vertrauensentscheidungen abhängig. Fehlende Zeitstempel, Toolwarnungen oder ein falscher Herausgeber blockieren den Paketbau. Nach der Signatur keine Ressourcen mehr ändern. [RFC-3161-Zeitstempel](https://learn.microsoft.com/en-us/windows/win32/seccrypto/time-stamping-authenticode-signatures)
4. Das fertige ZIP erneut entpacken. Beide Signaturen und die ZIP-Prüfsumme gegen den geprüften Release-Artefaktstand abgleichen. Auf einem separaten Windows-11-Testsystem aus dem vorgesehenen HTTPS-Download kurz starten. Manager öffnen, Wallpaper aktivieren und beenden. Dabei SmartScreen, Defender und Smart App Control jeweils getrennt beobachten. Datum, Windows-Build, Schutzmodus, Signierer, Zeitstempel und Hash protokollieren.

## Defender-Fehlalarm melden

1. Die betroffene EXE oder den Installer aus genau der veröffentlichten Version identifizieren. Hash, Signierer, Produktversion, Erkennungsname beziehungsweise Dialog, Zeitpunkt, Defender-Signaturversion und Download-URL erfassen. Private Benutzereinstellungen und Logs aus der Probe ausschließen.
2. Im Microsoft-Portal **Software developer** wählen und die Datei als falsch klassifiziert einreichen. Den beabsichtigten Ablauf kurz erklären: Der Manager öffnet eine lokale Vorschau. Der Benutzer aktiviert ein Wallpaper. Die Runtime rendert in eigenen Fenstern am Explorer-Desktop, kommuniziert lokal und lässt sich beenden. Den exakten Link und die SHA-256-Prüfsumme der Probe angeben. Fallnummer aufbewahren. [Microsoft Security Intelligence · Dateieinreichung](https://www.microsoft.com/en-us/wdsi/filesubmission)
3. Die Antwort abwarten und denselben Hash mit aktualisierten Sicherheitsinformationen erneut prüfen. Eine neue Binärdatei separat erfassen. Veröffentlichungsstatus und etwaige Sperren transparent dokumentieren.

## SmartScreen und Smart App Control

SmartScreen verwendet unter anderem Datei- und Herausgeberreputation. Über Versionen denselben legitim bestätigten Herausgeber und eine stabile Downloadadresse verwenden. Eine neue vorbildlich signierte Version kann anfangs eine Warnung zeigen. OV oder EV allein geben keine sofortige positive Reputation. Für Consumer-Reputation nennt Microsoft keinen manuellen Freischaltantrag. Eine Defender-Fehlalarmmeldung betrifft eine Klassifizierung, die SmartScreen-Reputation baut sich über reguläre Nutzung auf. [Microsoft zu SmartScreen-Reputation](https://learn.microsoft.com/windows/apps/package-and-deploy/smartscreen-reputation)

Smart App Control entscheidet bei der Codeausführung anhand von Microsofts Vertrauenssignalen und anerkannten Signaturen. Den endgültigen signierten Build auf einem aktuellen Windows 11 mit SAC im Modus **Ein** prüfen. Auch Kindprozesse und gegebenenfalls Installer-Helfer gehören in den Nachweis. Die Schutzmechanismen bleiben während der Prüfung aktiv. [Microsoft zu Smart App Control](https://learn.microsoft.com/en-us/windows/security/application-security/application-control/smart-app-control)

## Kurze Verifikation am 29. November 2026

- Beide x64-EXEs des neuen Testpakets melden Datei-Version 0.5.0.0 und den jeweiligen ursprünglichen Dateinamen. `dumpbin` bestätigt ASLR, DEP und instrumentierte CFG-Funktionstabellen. Die ursprüngliche ZIP-Prüfsumme blieb identisch.
- Der Portable-Smoke-Test hat **21 Bibliothekseinträge** aus dem entpackten Test-ZIP auf der realen Dreimonitor-Installation aktiviert. Er prüfte den Start zur Vorschau, vollständiges Beenden, Preset-Laden und die relative Auflösung des Clips nach Verschieben des Ordners. Smoke-Protokoll (`build/trust-050/package-smoke.json`, local only)
- Der gezielte lokale Defender-Scan des extrahierten Testpakets wurde mit Echtzeitschutz und Signaturstand `1.463.510.0` ausgeführt. In der Erkennungshistorie gab es **0 zum Ordner passende Funde**. Dieser Befund gilt für diese Stichprobe.
- Ein echter SignTool-Aufruf mit absichtlich nicht vorhandenem Zertifikat scheiterte. Im Zielordner erschien kein ZIP. Offen sind eine erfolgreiche Signatur und ein echter RFC-3161-Zeitstempel mit verifizierter Herausgeberidentität sowie der anschließende Test über den öffentlichen Downloadpfad mit SmartScreen und erzwungenem SAC.
