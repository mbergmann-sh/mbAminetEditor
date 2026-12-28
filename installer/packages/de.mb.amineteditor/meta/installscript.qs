// Legt Verknüpfungen an und installiert bei Bedarf die Microsoft-Laufzeit.
// Die Verknüpfungen entfernt der Uninstaller selbst wieder.
function Component()
{
    // Feste Kennung in der Windows-Softwareverwaltung: So gibt es immer nur
    // einen Eintrag, und der Installer findet eine ältere Version wieder.
    if (installer.isInstaller())
        installer.setValue("ProductUUID", "{6E1B5C0A-3D0E-4C52-9B7B-6D62414D4554}");
}

Component.prototype.createOperations = function()
{
    component.createOperations();
    if (systemInfo.productType !== "windows")
        return;

    component.addOperation("CreateShortcut",
        "@TargetDir@/mbAminetEditor.exe",
        "@StartMenuDir@/mbAminetEditor.lnk",
        "workingDirectory=@TargetDir@");
    component.addOperation("CreateShortcut",
        "@TargetDir@/Uninstall.exe",
        "@StartMenuDir@/Uninstall mbAminetEditor.lnk",
        "workingDirectory=@TargetDir@");

    // vc_redist liegt nur bei, wenn die Laufzeit-DLLs beim Bauen mit Visual C++
    // nicht gefunden wurden. Ob es im Paket steckt, entscheidet sich erst nach
    // dem Entpacken, deshalb cmd. Die Laufzeit bleibt bei der Deinstallation
    // erhalten, weil andere Programme sie mitbenutzen können.
    component.addOperation("Execute", "{0,1638,3010}", "cmd", "/c",
        "if exist vc_redist.x64.exe (vc_redist.x64.exe /install /quiet /norestart)",
        "workingdirectory=@TargetDir@");
};
