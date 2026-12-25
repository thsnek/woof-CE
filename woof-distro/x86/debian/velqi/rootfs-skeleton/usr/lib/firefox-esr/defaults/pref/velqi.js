// Velqi OS 0.2.0 Firefox ESR defaults (low-RAM & software-rendering friendly)
pref("dom.ipc.processCount", 2);
pref("browser.cache.disk.smart_size.enabled", false);
pref("browser.cache.disk.capacity", 131072);
pref("browser.cache.memory.capacity", 65536);
pref("browser.tabs.unloadOnLowMemory", true);
pref("browser.shell.checkDefaultBrowser", false);
pref("toolkit.telemetry.enabled", false);
pref("datareporting.healthreport.uploadEnabled", false);
pref("widget.use-xdg-desktop-portal.file-picker", 0);
pref("browser.download.useDownloadDir", true);
pref("gfx.webrender.software", true);
