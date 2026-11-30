#include "i18n.h"

namespace {
struct Row { S key; const wchar_t* t[4]; };   // English, Arabic, French, Spanish

const Row kRows[] = {
    {S::AppName, L"Tavrynexo Driver Updater", L"Tavrynexo Driver Updater", L"Tavrynexo Driver Updater", L"Tavrynexo Driver Updater"},
    {S::NavOverview, L"OVERVIEW", L"نظرة عامة", L"APERÇU", L"RESUMEN"},
    {S::NavScan, L"SCAN", L"الفحص", L"ANALYSE", L"ANÁLISIS"},
    {S::NavBackup, L"BACKUP", L"النسخ الاحتياطي", L"SAUVEGARDE", L"COPIA"},
    {S::NavRestore, L"RESTORE", L"الاستعادة", L"RESTAURATION", L"RESTAURAR"},
    {S::NavSettings, L"SETTINGS", L"الإعدادات", L"PARAMÈTRES", L"AJUSTES"},
    {S::TitleOverview, L"Overview", L"نظرة عامة", L"Aperçu", L"Resumen"},
    {S::TitleScan, L"Scan result", L"نتيجة الفحص", L"Résultat de l'analyse", L"Resultado del análisis"},
    {S::TitleBackup, L"Driver backup", L"النسخ الاحتياطي للتعريفات", L"Sauvegarde des pilotes", L"Copia de controladores"},
    {S::TitleRestore, L"Restore & history", L"الاستعادة والسجل", L"Restauration et historique", L"Restauración e historial"},
    {S::TitleSettings, L"Settings", L"الإعدادات", L"Paramètres", L"Ajustes"},
    {S::LastScan, L"Last scan", L"آخر فحص", L"Dernière analyse", L"Último análisis"},
    {S::NeverScanned, L"Not scanned yet", L"لم يتم الفحص بعد", L"Pas encore analysé", L"Aún sin analizar"},
    {S::UpToDate, L"drivers up-to-date", L"تعريفات محدّثة", L"pilotes à jour", L"controladores al día"},
    {S::Outdated, L"drivers outdated", L"تعريفات قديمة", L"pilotes obsolètes", L"controladores obsoletos"},
    {S::DevicesScanned, L"Devices scanned", L"جهاز تم فحصه", L"Appareils analysés", L"Dispositivos analizados"},
    {S::ScanNow, L"Scan now", L"افحص الآن", L"Analyser", L"Analizar ahora"},
    {S::Scanning, L"Scanning…", L"جارٍ الفحص…", L"Analyse en cours…", L"Analizando…"},
    {S::Working, L"Working…", L"جارٍ العمل…", L"Traitement…", L"Procesando…"},
    {S::StReading, L"Reading installed devices…", L"قراءة الأجهزة المثبتة…", L"Lecture des périphériques…", L"Leyendo dispositivos instalados…"},
    {S::StSearching, L"Searching Windows Update for drivers…", L"البحث عن تعريفات في Windows Update…", L"Recherche de pilotes sur Windows Update…", L"Buscando controladores en Windows Update…"},
    {S::StBackup, L"Backing up current drivers…", L"نسخ التعريفات الحالية احتياطياً…", L"Sauvegarde des pilotes actuels…", L"Copiando los controladores actuales…"},
    {S::StRestorePoint, L"Creating system restore point…", L"إنشاء نقطة استعادة للنظام…", L"Création du point de restauration…", L"Creando punto de restauración…"},
    {S::StDownloading, L"Downloading", L"جارٍ التنزيل", L"Téléchargement", L"Descargando"},
    {S::StInstalling, L"Installing", L"جارٍ التثبيت", L"Installation", L"Instalando"},
    {S::StRestoring, L"Restoring drivers…", L"جارٍ استعادة التعريفات…", L"Restauration des pilotes…", L"Restaurando controladores…"},
    {S::StDone, L"Done", L"اكتملت العملية", L"Terminé", L"Completado"},
    {S::SystemInfo, L"System information", L"معلومات النظام", L"Informations système", L"Información del sistema"},
    {S::LblOS, L"Operating system", L"نظام التشغيل", L"Système", L"Sistema"},
    {S::LblComputer, L"System name", L"اسم الجهاز", L"Nom du système", L"Nombre del sistema"},
    {S::LblCpu, L"Processor", L"المعالج", L"Processeur", L"Procesador"},
    {S::LblBoard, L"Mainboard", L"اللوحة الأم", L"Carte mère", L"Placa base"},
    {S::LblRam, L"RAM", L"الذاكرة", L"RAM", L"RAM"},
    {S::UpdateSelected, L"Update selected", L"تحديث المحدد", L"Mettre à jour", L"Actualizar selección"},
    {S::SelectAll, L"Select all", L"تحديد الكل", L"Tout cocher", L"Seleccionar todo"},
    {S::SelectNone, L"Select none", L"إلغاء التحديد", L"Tout décocher", L"Quitar selección"},
    {S::NothingFound, L"Your drivers are up to date.", L"تعريفاتك محدّثة بالكامل.", L"Vos pilotes sont à jour.", L"Tus controladores están al día."},
    {S::OutdatedFound, L"outdated drivers found", L"تم العثور على تعريفات قديمة", L"pilotes obsolètes trouvés", L"controladores obsoletos encontrados"},
    {S::DriverDate, L"Driver date", L"تاريخ التعريف", L"Date du pilote", L"Fecha del controlador"},
    {S::Installed, L"Installed", L"المثبّت", L"Installé", L"Instalado"},
    {S::ScanFirst, L"Run a scan to look for driver updates.", L"ابدأ الفحص للبحث عن تحديثات التعريفات.", L"Lancez une analyse pour rechercher des mises à jour.", L"Ejecuta un análisis para buscar actualizaciones."},
    {S::BackupDesc, L"A full backup of all installed drivers and a Windows restore point are created automatically before every update. You can also create a backup manually.", L"يتم إنشاء نسخة احتياطية كاملة لكل التعريفات ونقطة استعادة لنظام Windows تلقائياً قبل كل تحديث. يمكنك أيضاً إنشاء نسخة يدوياً.", L"Une sauvegarde complète des pilotes et un point de restauration Windows sont créés automatiquement avant chaque mise à jour. Vous pouvez aussi sauvegarder manuellement.", L"Antes de cada actualización se crea automáticamente una copia completa de los controladores y un punto de restauración de Windows. También puedes crearla manualmente."},
    {S::CreateBackup, L"Create backup now", L"إنشاء نسخة الآن", L"Sauvegarder maintenant", L"Crear copia ahora"},
    {S::OpenFolder, L"Open folder", L"فتح المجلد", L"Ouvrir le dossier", L"Abrir carpeta"},
    {S::Backups, L"Available backups", L"النسخ المتوفرة", L"Sauvegardes disponibles", L"Copias disponibles"},
    {S::NoBackups, L"No backups yet.", L"لا توجد نسخ بعد.", L"Aucune sauvegarde.", L"Aún no hay copias."},
    {S::DriversWord, L"drivers", L"تعريف", L"pilotes", L"controladores"},
    {S::RestoreSelected, L"Restore selected backup", L"استعادة النسخة المحددة", L"Restaurer la sauvegarde", L"Restaurar copia seleccionada"},
    {S::History, L"Installation history", L"سجل التثبيت", L"Historique d'installation", L"Historial de instalación"},
    {S::NoHistory, L"No history yet.", L"لا يوجد سجل بعد.", L"Aucun historique.", L"Aún no hay historial."},
    {S::Language, L"Language", L"اللغة", L"Langue", L"Idioma"},
    {S::Scheduler, L"Automatic scan & update", L"الفحص والتحديث التلقائي", L"Analyse et mise à jour automatiques", L"Análisis y actualización automáticos"},
    {S::SchedEnable, L"Enable scheduler", L"تفعيل الجدولة", L"Activer la planification", L"Activar programación"},
    {S::Frequency, L"Frequency", L"التكرار", L"Fréquence", L"Frecuencia"},
    {S::Daily, L"Daily", L"يومياً", L"Quotidien", L"Diario"},
    {S::Weekly, L"Weekly", L"أسبوعياً", L"Hebdomadaire", L"Semanal"},
    {S::Monthly, L"Monthly", L"شهرياً", L"Mensuel", L"Mensual"},
    {S::TimeOfDay, L"Time", L"الوقت", L"Heure", L"Hora"},
    {S::OpenWU, L"Open Windows Update", L"فتح Windows Update", L"Ouvrir Windows Update", L"Abrir Windows Update"},
    {S::OpenData, L"Open data folder", L"فتح مجلد البيانات", L"Ouvrir le dossier de données", L"Abrir carpeta de datos"},
    {S::SafetyNote, L"Safety: backup + restore point are mandatory before every installation.", L"الأمان: النسخة الاحتياطية ونقطة الاستعادة إلزاميتان قبل أي تثبيت.", L"Sécurité : sauvegarde + point de restauration obligatoires avant toute installation.", L"Seguridad: copia y punto de restauración obligatorios antes de instalar."},
    {S::Reboot, L"A restart is required to finish the installation.", L"يلزم إعادة تشغيل الجهاز لإكمال التثبيت.", L"Un redémarrage est nécessaire pour terminer l'installation.", L"Se requiere reiniciar para completar la instalación."},
    {S::ResultFmt, L"%d installed, %d failed", L"تم تثبيت %d، فشل %d", L"%d installé(s), %d échec(s)", L"%d instalados, %d fallidos"},
    {S::ErrBackup, L"Driver backup failed. Nothing was installed.", L"فشل النسخ الاحتياطي للتعريفات. لم يتم تثبيت أي شيء.", L"Échec de la sauvegarde. Rien n'a été installé.", L"Falló la copia de controladores. No se instaló nada."},
    {S::ErrRestorePoint, L"Could not create a restore point (is System Protection enabled?). Nothing was installed.", L"تعذر إنشاء نقطة استعادة (هل حماية النظام مفعّلة؟). لم يتم تثبيت أي شيء.", L"Impossible de créer un point de restauration (Protection du système activée ?). Rien n'a été installé.", L"No se pudo crear el punto de restauración (¿Protección del sistema activada?). No se instaló nada."},
    {S::ErrSearch, L"Search failed. Check your internet connection.", L"فشل البحث. تحقق من اتصال الإنترنت.", L"Échec de la recherche. Vérifiez votre connexion.", L"Falló la búsqueda. Comprueba tu conexión."},
    {S::ErrAdmin, L"Administrator rights are required.", L"مطلوب صلاحيات المسؤول.", L"Droits administrateur requis.", L"Se requieren permisos de administrador."},
    {S::ConfirmRestore, L"Restore the selected driver backup? Drivers that were changed since will be replaced by the backed-up versions.", L"استعادة نسخة التعريفات المحددة؟ ستُستبدل التعريفات التي تغيّرت بالنسخ المحفوظة.", L"Restaurer la sauvegarde sélectionnée ? Les pilotes modifiés seront remplacés.", L"¿Restaurar la copia seleccionada? Los controladores modificados se reemplazarán."},
    {S::BackupDone, L"Backup created successfully.", L"تم إنشاء النسخة الاحتياطية بنجاح.", L"Sauvegarde créée avec succès.", L"Copia creada correctamente."},
    {S::RestoreDone, L"Restore finished. A restart may be required.", L"اكتملت الاستعادة. قد يلزم إعادة التشغيل.", L"Restauration terminée. Un redémarrage peut être nécessaire.", L"Restauración completada. Puede requerirse reiniciar."},
    {S::Source, L"Driver source", L"مصدر التعريفات", L"Source des pilotes", L"Origen de controladores"},
    {S::NoSelection, L"Select a backup first.", L"اختر نسخة أولاً.", L"Sélectionnez d'abord une sauvegarde.", L"Selecciona una copia primero."},
    {S::StVerifying, L"Verifying driver signatures…", L"التحقق من توقيع التعريفات…", L"Vérification des signatures…", L"Verificando firmas de controladores…"},
    {S::ProblemDevices, L"Devices needing attention", L"أجهزة تحتاج إلى معالجة", L"Périphériques à vérifier", L"Dispositivos que requieren atención"},
    {S::ProblemCodeFmt, L"Error code %d", L"رمز الخطأ %d", L"Code d'erreur %d", L"Código de error %d"},
    {S::NoDriverInstalled, L"No driver installed", L"لا يوجد تعريف مثبّت", L"Aucun pilote installé", L"Sin controlador instalado"},
    {S::OpenDevMgr, L"Device Manager", L"إدارة الأجهزة", L"Gestionnaire de périphériques", L"Administrador de dispositivos"},
    {S::NotNewer, L"not newer than installed", L"ليس أحدث من المثبّت", L"pas plus récent que l'installé", L"no es más reciente que el instalado"},
    {S::NeedsAttention, L"devices need attention", L"أجهزة تحتاج معالجة", L"périphériques à vérifier", L"dispositivos requieren atención"},
    {S::CatalogLabel, L"Driver catalog", L"كتالوج التعريفات", L"Catalogue de pilotes", L"Catálogo de controladores"},
    {S::NotConfigured, L"not configured (set CatalogUrl in settings.ini)", L"غير مُهيّأ (حدّد CatalogUrl في settings.ini)", L"non configuré (CatalogUrl dans settings.ini)", L"no configurado (CatalogUrl en settings.ini)"},
    {S::KindInstall, L"Install", L"تثبيت", L"Installation", L"Instalación"},
    {S::KindBackup, L"Backup", L"نسخ احتياطي", L"Sauvegarde", L"Copia"},
    {S::KindRestore, L"Restore", L"استعادة", L"Restauration", L"Restauración"},
    {S::KindVerify, L"Signature", L"التوقيع", L"Signature", L"Firma"},
    {S::ResOk, L"OK", L"نجح", L"Réussi", L"Correcto"},
    {S::ResFailed, L"Failed", L"فشل", L"Échec", L"Fallido"},
    {S::RepairsDevice, L"repairs a device", L"يُصلح جهازاً", L"répare un périphérique", L"repara un dispositivo"},
    {S::OpBusy, L"Another operation is running.", L"هناك عملية أخرى قيد التنفيذ.", L"Une autre opération est en cours.", L"Hay otra operación en curso."},
};

const wchar_t* g_table[(int)S::Count_][4] = {};
std::atomic<int> g_lang{0};

struct Init {
    Init() {
        for (const Row& r : kRows)
            for (int i = 0; i < 4; ++i) g_table[(int)r.key][i] = r.t[i];
        for (int k = 0; k < (int)S::Count_; ++k)
            for (int i = 0; i < 4; ++i)
                if (!g_table[k][i]) g_table[k][i] = g_table[k][0] ? g_table[k][0] : L"";
    }
} g_init;
}  // namespace

namespace i18n {
void SetLanguage(Lang l) { g_lang = (int)l; }
Lang GetLanguage() { return (Lang)g_lang.load(); }
bool IsRtl() { return GetLanguage() == Lang::Arabic; }
const wchar_t* Tr(S key) { return g_table[(int)key][g_lang.load()]; }

Lang DetectSystemLanguage() {
    wchar_t name[LOCALE_NAME_MAX_LENGTH] = {};
    if (GetUserDefaultLocaleName(name, LOCALE_NAME_MAX_LENGTH)) {
        if (wcsncmp(name, L"ar", 2) == 0) return Lang::Arabic;
        if (wcsncmp(name, L"fr", 2) == 0) return Lang::French;
        if (wcsncmp(name, L"es", 2) == 0) return Lang::Spanish;
    }
    return Lang::English;
}

const wchar_t* LanguageName(Lang l) {
    switch (l) {
        case Lang::Arabic: return L"العربية";
        case Lang::French: return L"Français";
        case Lang::Spanish: return L"Español";
        default: return L"English";
    }
}
}  // namespace i18n
