// Steuert die Seiten von Installer und Uninstaller:
// - ältere Version suchen und nach Rückfrage entfernen oder abbrechen
// - im Wartungsprogramm (Uninstall.exe) nur die Deinstallation anbieten

var APP = "mbAminetEditor";
var APP_EXE = "mbAminetEditor.exe";
var TOOL_EXE = "Uninstall.exe";
var UNINSTALL_KEY = "\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall";

function Controller()
{
    // Es gibt nur ein Paket, die Auswahlseite wäre leer.
    installer.setDefaultPageVisible(QInstaller.ComponentSelection, false);
}

function text(german, english)
{
    return /^de/i.test(installer.value("UILanguage", "de")) ? german : english;
}

function nativePath(path)
{
    return path.replace(/\//g, "\\");
}

// --- Vorhandene Installationen finden

function addInstallation(list, dir, version)
{
    if (!dir)
        return;
    dir = dir.replace(/\\/g, "/").replace(/\/+$/, "");
    // Beide Dateien müssen da sein, sonst könnte Uninstall.exe zu einem
    // fremden Programm gehören.
    if (!installer.fileExists(dir + "/" + TOOL_EXE) || !installer.fileExists(dir + "/" + APP_EXE))
        return;
    for (var i = 0; i < list.length; ++i) {
        if (list[i].dir.toLowerCase() === dir.toLowerCase())
            return;
    }
    list.push({ dir: dir, version: version || "" });
}

function findInstallations()
{
    var found = [];
    var roots = ["HKEY_CURRENT_USER", "HKEY_LOCAL_MACHINE"];
    for (var r = 0; r < roots.length; ++r) {
        var result = installer.execute("reg", ["query", roots[r] + UNINSTALL_KEY, "/s"]);
        if (result.length < 2 || result[1] !== 0)
            continue;
        var key = "";
        var lines = result[0].split(/\r?\n/);
        for (var i = 0; i < lines.length; ++i) {
            if (/^HKEY_/.test(lines[i])) {
                key = lines[i].replace(/\s+$/, "");
                continue;
            }
            var match = /^\s+DisplayName\s+REG_SZ\s+(.*?)\s*$/.exec(lines[i]);
            if (match && match[1] === APP) {
                addInstallation(found, installer.value(key + "\\InstallLocation", ""),
                                installer.value(key + "\\DisplayVersion", ""));
            }
        }
    }
    // Falls der Eintrag in der Softwareverwaltung fehlt: Standardpfade und das
    // gewählte Verzeichnis direkt ansehen.
    addInstallation(found, "C:/mbAmineteditor");
    var programs = installer.value("ApplicationsDirX64", "");
    if (programs)
        addInstallation(found, programs + "/" + APP);
    addInstallation(found, installer.value("TargetDir", ""));
    return found;
}

// --- Entfernen

// Fragt so lange nach, bis das Programm beendet ist. false = abgebrochen.
function waitUntilClosed()
{
    while (installer.isProcessRunning(APP_EXE)) {
        var answer = QMessageBox.warning("mbae.running", APP,
            text("mbAminetEditor läuft noch. Bitte das Programm beenden und dann „Wiederholen“ wählen.",
                 "mbAminetEditor is still running. Please close it and then choose Retry."),
            QMessageBox.Retry | QMessageBox.Cancel);
        if (answer !== QMessageBox.Retry)
            return false;
    }
    return true;
}

function removeInstallation(old)
{
    var tool = old.dir + "/" + TOOL_EXE;
    installer.execute(tool, ["purge", "--confirm-command", "--accept-messages"]);

    // Uninstall.exe löscht sich erst kurz nach dem Beenden selbst.
    for (var i = 0; i < 20 && installer.fileExists(tool); ++i)
        installer.execute("ping", ["-n", "2", "127.0.0.1"]);

    return !installer.fileExists(tool) && !installer.fileExists(old.dir + "/" + APP_EXE);
}

// true = es ist keine ältere Version (mehr) da, false = Installation abbrechen.
function handleOldVersions()
{
    var found = findInstallations();
    for (var i = 0; i < found.length; ++i) {
        var name = APP + (found[i].version ? " " + found[i].version : "");
        var dir = nativePath(found[i].dir);
        var answer = QMessageBox.question("mbae.oldversion", APP,
            text(name + " ist bereits installiert:\n" + dir
                 + "\n\nSoll diese Version zuerst deinstalliert werden?"
                 + "\nBei „Nein“ wird die Installation abgebrochen.",
                 name + " is already installed:\n" + dir
                 + "\n\nUninstall this version first?"
                 + "\nChoosing No cancels the installation."),
            QMessageBox.Yes | QMessageBox.No);
        if (answer !== QMessageBox.Yes || !waitUntilClosed())
            return false;
        if (!removeInstallation(found[i])) {
            QMessageBox.critical("mbae.removefailed", APP,
                text("Die alte Version ließ sich nicht vollständig entfernen:\n" + dir
                     + "\n\nDie Installation wird abgebrochen. Bitte Uninstall.exe in diesem Verzeichnis von Hand starten.",
                     "The old version could not be removed completely:\n" + dir
                     + "\n\nThe installation will be cancelled. Please run Uninstall.exe in that folder yourself."),
                QMessageBox.Ok);
            return false;
        }
    }
    return true;
}

// --- Seiten

Controller.prototype.IntroductionPageCallback = function()
{
    if (installer.isInstaller())
        return;

    // Uninstall.exe: "Hinzufügen" und "Aktualisieren" gibt es hier nicht. Das
    // Framework blendet die Knöpfe nach diesem Aufruf wieder ein, deshalb
    // bekommen sie zusätzlich die Höhe 0.
    var page = gui.currentPageWidget();
    gui.findChild(page, "PackageManagerRadioButton").maximumHeight = 0;
    gui.findChild(page, "UpdaterRadioButton").maximumHeight = 0;
    var uninstall = gui.findChild(page, "UninstallerRadioButton");
    uninstall.checked = true;
    uninstall.text = text("mbAminetEditor deinstallieren", "Uninstall mbAminetEditor");
    page.MessageLabel.text = text("Dieses Programm entfernt mbAminetEditor von diesem Rechner.",
                                  "This program removes mbAminetEditor from this computer.");
};

// Erste Seite nach der Begrüßung. Auf der Begrüßungsseite selbst lässt sich der
// Installer noch nicht beenden.
Controller.prototype.TargetDirectoryPageCallback = function()
{
    if (installer.isInstaller() && !handleOldVersions())
        gui.rejectWithoutPrompt();
};

// Folgt auf die Verzeichnisauswahl: Das gewählte Verzeichnis kann ein anderes
// sein als vorgeschlagen.
Controller.prototype.LicenseAgreementPageCallback = function()
{
    if (!installer.isInstaller())
        return;
    if (!handleOldVersions()) {
        gui.rejectWithoutPrompt();
        return;
    }
    var dir = installer.value("TargetDir", "");
    if (installer.fileExists(dir + "/" + TOOL_EXE)) {
        QMessageBox.warning("mbae.foreigndir", APP,
            text("In diesem Verzeichnis liegt bereits ein anderes Programm mit einer Uninstall.exe:\n",
                 "This folder already contains another program with an Uninstall.exe:\n")
            + nativePath(dir)
            + text("\n\nBitte ein anderes Verzeichnis wählen.", "\n\nPlease choose another folder."),
            QMessageBox.Ok);
        gui.clickButton(buttons.BackButton);
    }
};

Controller.prototype.ReadyForInstallationPageCallback = function()
{
    if (!installer.isUninstaller())
        return;
    // Der Standardtext kündigt an, das ganze Verzeichnis zu löschen. Das stimmt
    // hier nicht, siehe RemoveTargetDir in config.xml.
    gui.currentPageWidget().MessageLabel.text =
        text("mbAminetEditor wird jetzt entfernt aus:\n", "mbAminetEditor will now be removed from:\n")
        + nativePath(installer.value("TargetDir", ""))
        + text("\n\nEigene Dateien in diesem Verzeichnis und die Voreinstellungen bleiben erhalten.",
               "\n\nYour own files in this folder and the preferences are kept.");
    if (!waitUntilClosed())
        gui.rejectWithoutPrompt();
};
