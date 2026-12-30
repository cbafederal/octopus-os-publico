// Navegador de OCTOPUS: lo repone octo-web cada vez que abre. Los permisos por sitio los guarda Firefox aparte.
user_pref("octopus.navegador", true);
user_pref("toolkit.legacyUserProfileCustomizations.stylesheets", true);
// cookies solo del sitio que se está viendo y hasta cerrar; las de terceros, nunca. Con octopus.estricto (botón de OCTO) no guarda ningún sitio
user_pref("network.cookie.cookieBehavior", 1);
user_pref("browser.contentblocking.category", "custom");
user_pref("privacy.sanitize.sanitizeOnShutdown", true);
user_pref("privacy.sanitize.clearOnShutdown.hasMigratedToNewPrefs3", true);
user_pref("privacy.clearOnShutdown_v2.cookiesAndStorage", true);
user_pref("privacy.clearOnShutdown_v2.cache", true);
user_pref("privacy.clearOnShutdown_v2.browsingHistoryAndDownloads", false);
user_pref("privacy.clearOnShutdown_v2.historyFormDataAndDownloads", false);
user_pref("privacy.clearOnShutdown_v2.formdata", false);
user_pref("privacy.clearOnShutdown_v2.siteSettings", false);
user_pref("signon.rememberSignons", false);
// rastreadores, minería y huella digital
user_pref("privacy.trackingprotection.enabled", true);
user_pref("privacy.trackingprotection.cryptomining.enabled", true);
user_pref("privacy.trackingprotection.fingerprinting.enabled", true);
user_pref("privacy.trackingprotection.socialtracking.enabled", true);
user_pref("privacy.trackingprotection.emailtracking.enabled", true);
user_pref("privacy.globalprivacycontrol.enabled", true);
// páginas con virus o estafas: las corta Quad9 al buscar la dirección (el Firefox de Alpine viene sin las listas de Google).
// Arranca apagado (5) y octopus.js lo pone estricto (3) apenas Quad9 contesta. El modo 2 no sirve: si Quad9 dice «no existe», le pregunta igual a la red
user_pref("network.trr.mode", 5);
user_pref("network.trr.confirmationNS", "skip");
user_pref("network.trr.uri", "https://dns.quad9.net/dns-query");
user_pref("network.trr.custom_uri", "https://dns.quad9.net/dns-query");
user_pref("network.trr.bootstrapAddr", "9.9.9.9");
user_pref("doh-rollout.disable-heuristics", true);
user_pref("dom.security.https_only_mode", true);
// avisos truchos y descargas: nada se abre solo
user_pref("permissions.default.desktop-notification", 2);
user_pref("browser.download.useDownloadDir", false);
user_pref("browser.download.always_ask_before_handling_new_types", true);
user_pref("browser.download.manager.addToRecentDocs", false);
user_pref("dom.disable_open_during_load", true);
user_pref("media.autoplay.default", 5);
// pantalla
user_pref("browser.startup.page", 1);
user_pref("browser.startup.homepage", "file:///usr/share/octopus/navegador/inicio.html");
user_pref("browser.startup.homepage_override.mstone", "ignore");
user_pref("browser.sessionstore.resume_from_crash", false);
user_pref("browser.aboutwelcome.enabled", false);
user_pref("browser.shell.checkDefaultBrowser", false);
user_pref("browser.tabs.warnOnClose", false);
user_pref("browser.tabs.firefox-view", false);
user_pref("browser.toolbars.bookmarks.visibility", "never");
user_pref("browser.ml.chat.enabled", false);
user_pref("sidebar.revamp", false);
user_pref("extensions.pocket.enabled", false);
user_pref("identity.fxaccounts.enabled", false);
user_pref("ui.systemUsesDarkTheme", 1);
user_pref("browser.theme.toolbar-theme", 0);
user_pref("browser.urlbar.suggest.quicksuggest.sponsored", false);
user_pref("browser.urlbar.suggest.quicksuggest.nonsponsored", false);
// máquinas chicas
user_pref("browser.sessionhistory.max_total_viewers", 2);
user_pref("browser.tabs.unloadOnLowMemory", true);
user_pref("datareporting.policy.dataSubmissionEnabled", false);
