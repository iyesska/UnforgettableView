#include "core/text/localization.h"

#include <windows.h>

#include <atomic>
#include <unordered_map>

namespace uf::core {
namespace {

std::atomic<Language> g_language{ Language::English };

const std::unordered_map<std::wstring_view, const wchar_t*> kSpanish{
    // Window chrome and shared controls.
    { L"Minimize", L"Minimizar" },
    { L"Maximize", L"Maximizar" },
    { L"Restore", L"Restaurar" },
    { L"Close", L"Cerrar" },
    { L"Open", L"Abrir" },
    { L"Open file", L"Abrir archivo" },
    { L"Open folder", L"Abrir carpeta" },
    { L"Previous file", L"Archivo anterior" },
    { L"Next file", L"Archivo siguiente" },
    { L"Grid", L"Cuadrícula" },
    { L"Fit", L"Ajustar" },
    { L"Actual size", L"Tamaño real" },
    { L"Rotate", L"Girar" },
    { L"Slideshow", L"Presentación" },
    { L"Stop slideshow", L"Detener presentación" },
    { L"Info", L"Información" },
    { L"More", L"Más" },
    { L"Settings", L"Ajustes" },
    { L"Fullscreen", L"Pantalla completa" },
    { L"Exit fullscreen", L"Salir de pantalla completa" },
    { L"New tab", L"Nueva pestaña" },
    { L"Close tab", L"Cerrar pestaña" },
    { L"Tabs", L"Pestañas" },
    { L"Toolbar", L"Barra de herramientas" },
    { L"Transport", L"Controles de reproducción" },
    { L"Status", L"Estado" },
    { L"Menu", L"Menú" },
    { L"Play", L"Reproducir" },
    { L"Pause", L"Pausa" },
    { L"Previous", L"Anterior" },
    { L"Next", L"Siguiente" },
    { L"Step back", L"Retroceder un fotograma" },
    { L"Step forward", L"Avanzar un fotograma" },
    { L"Mute", L"Silenciar" },
    { L"Unmute", L"Activar sonido" },
    { L"Volume", L"Volumen" },
    { L"Speed", L"Velocidad" },
    { L"Loop", L"Repetir" },
    { L"Loop A-B", L"Repetir A-B" },
    { L"Mark A", L"Marcar A" },
    { L"Mark B", L"Marcar B" },
    { L"Clear loop", L"Borrar repetición" },
    { L"Subtitles", L"Subtítulos" },
    { L"Audio track", L"Pista de audio" },
    { L"Chapters", L"Capítulos" },
    { L"Chapter {}", L"Capítulo {}" },
    { L"Start of the file", L"Inicio del archivo" },
    { L"Tracks", L"Pistas" },
    { L"Off", L"Desactivado" },
    { L"On", L"Activado" },
    { L"No subtitles", L"Sin subtítulos" },
    { L"Load subtitle…", L"Cargar subtítulo…" },
    { L"Load subtitle", L"Cargar subtítulo" },
    { L"Subtitle files", L"Archivos de subtítulos" },
    { L"Subtitle loaded", L"Subtítulo cargado" },
    { L"The subtitle file could not be loaded.", L"No se pudo cargar el archivo de subtítulos." },
    { L"Open a video before loading subtitles.",
      L"Abre un vídeo antes de cargar subtítulos." },
    { L"Seek", L"Buscar" },
    { L"Timeline", L"Línea de tiempo" },
    { L"Picture", L"Imagen" },
    // Empty, loading and error states.
    { L"Open a file to begin", L"Abre un archivo para empezar" },
    { L"Drop an image, video, GIF or audio file here, or press Ctrl+O.",
      L"Arrastra aquí una imagen, un vídeo, un GIF o un archivo de audio, o pulsa Ctrl+O." },
    { L"UnforgettableView could not start.", L"No se pudo iniciar UnforgettableView." },
    { L"Direct2D could not be initialized.", L"No se pudo inicializar Direct2D." },
    { L"DirectWrite could not be initialized.", L"No se pudo inicializar DirectWrite." },
    { L"Windows Imaging Component could not be initialized.",
      L"No se pudo inicializar Windows Imaging Component." },
    { L"The typography system could not be initialized.",
      L"No se pudo inicializar el sistema tipográfico." },
    { L"The Direct2D render target could not be created.",
      L"No se pudo crear el destino de dibujo de Direct2D." },
    { L"The brand image could not be decoded.", L"No se pudo decodificar la imagen de marca." },
    { L"No font collection could be loaded.", L"No se pudo cargar ninguna colección de fuentes." },
    { L"The Windows font collection is unavailable.",
      L"La colección de fuentes de Windows no está disponible." },
    { L"The window class could not be registered ({}).",
      L"No se pudo registrar la clase de ventana ({})." },
    { L"The main window could not be created ({}).",
      L"No se pudo crear la ventana principal ({})." },
    { L"Loading…", L"Cargando…" },
    { L"This file can't be opened", L"No se puede abrir este archivo" },
    { L"The image is too large to open.", L"La imagen es demasiado grande para abrirla." },
    { L"Not enough memory to open this image.",
      L"No hay memoria suficiente para abrir esta imagen." },
    { L"Try another file.", L"Prueba con otro archivo." },
    { L"The file is empty.", L"El archivo está vacío." },
    { L"Unsupported format.", L"Formato no compatible." },
    { L"No supported files in this folder", L"No hay archivos compatibles en esta carpeta" },
    { L"{} items", L"{} elementos" },
    { L"1 item", L"1 elemento" },
    { L"Reading folder…", L"Leyendo carpeta…" },
    { L"Reading audio…", L"Leyendo audio…" },
    { L"Building the waveform…", L"Creando la forma de onda…" },
    { L"No audio in this file.", L"Este archivo no tiene audio." },
    { L"Open a file or drag one here.", L"Abre un archivo o arrástralo aquí." },
    // Metadata and info panel.
    { L"File", L"Archivo" },
    { L"Image", L"Imagen" },
    { L"Video", L"Vídeo" },
    { L"Audio", L"Audio" },
    { L"Metadata", L"Metadatos" },
    { L"Dimensions", L"Dimensiones" },
    { L"Size", L"Tamaño" },
    { L"Modified", L"Modificado" },
    { L"Folder", L"Carpeta" },
    { L"Files", L"Archivos" },
    { L"Files in this folder", L"Archivos en esta carpeta" },
    { L"Duration", L"Duración" },
    { L"Codec", L"Códec" },
    { L"Frame rate", L"Fotogramas por segundo" },
    { L"Bitrate", L"Tasa de bits" },
    { L"Camera", L"Cámara" },
    { L"Lens", L"Objetivo" },
    { L"ISO", L"ISO" },
    { L"Exposure", L"Exposición" },
    { L"Aperture", L"Apertura" },
    { L"Focal length", L"Distancia focal" },
    { L"Taken", L"Capturada" },
    { L"Orientation", L"Orientación" },
    { L"Path", L"Ruta" },
    { L"Format", L"Formato" },
    { L"Color space", L"Espacio de color" },
    { L"Channels", L"Canales" },
    // File actions.
    { L"Rename", L"Cambiar nombre" },
    { L"Delete", L"Eliminar" },
    { L"Show in Explorer", L"Mostrar en el Explorador" },
    { L"Open with", L"Abrir con" },
    { L"Copy path", L"Copiar ruta" },
    { L"Move to Recycle Bin", L"Mover a la Papelera de reciclaje" },
    { L"Move to Recycle Bin?", L"¿Mover a la Papelera de reciclaje?" },
    { L"This file will be moved to the Recycle Bin.",
      L"Este archivo se moverá a la Papelera de reciclaje." },
    { L"Cancel", L"Cancelar" },
    { L"Save", L"Guardar" },
    { L"Name", L"Nombre" },
    { L"A file with that name already exists.", L"Ya existe un archivo con ese nombre." },
    { L"The file could not be renamed.", L"No se pudo cambiar el nombre del archivo." },
    { L"Delete permanently", L"Eliminar permanentemente" },
    // Status messages.
    { L"Opened {}", L"Abierto {}" },
    { L"Moved to Recycle Bin", L"Movido a la Papelera de reciclaje" },
    { L"Renamed to {}", L"Renombrado a {}" },
    { L"Playback failed: {}", L"Error de reproducción: {}" },
    { L"Playback stopped", L"Reproducción detenida" },
    { L"The playback engine (libmpv) is not available.",
      L"El motor de reproducción (libmpv) no está disponible." },
    { L"The playback engine (libmpv) is incomplete.",
      L"El motor de reproducción (libmpv) está incompleto." },
    { L"The playback engine could not be created.",
      L"No se pudo crear el motor de reproducción." },
    { L"The playback engine could not start: {}",
      L"No se pudo iniciar el motor de reproducción: {}" },
    { L"The file could not be played.", L"No se pudo reproducir el archivo." },
    { L"The playback surface could not be created.",
      L"No se pudo crear la superficie de reproducción." },
    { L"Mark B after A", L"Marca B después de A" },
    { L"Copied path", L"Ruta copiada" },
    { L"Loop A set at {}", L"A marcado en {}" },
    { L"Loop B set at {}", L"B marcado en {}" },
    { L"Loop cleared", L"Repetición borrada" },
    { L"A-B loop from {} to {}", L"Bucle A-B de {} a {}" },
    { L"No A-B loop", L"Sin bucle A-B" },
    { L"Loading media…", L"Cargando contenido…" },
    { L"Loading video…", L"Cargando vídeo…" },
    { L"Opening {}", L"Abriendo {}" },
    { L"Media", L"Medios" },
    { L"Container", L"Contenedor" },
    { L"Video codec", L"Códec de vídeo" },
    { L"Audio codec", L"Códec de audio" },
    { L"Frame rate", L"Fotogramas por segundo" },
    { L"Analyzing media…", L"Analizando contenido…" },
    { L"No media info", L"Sin información técnica" },
    { L"Analyzing audio…", L"Analizando audio…" },
    { L"No audio", L"Sin audio" },
    // Settings and language.
    { L"Language", L"Idioma" },
    { L"System", L"Sistema" },
    { L"English", L"Inglés" },
    { L"Spanish", L"Español" },
    { L"Theme", L"Tema" },
    { L"Dark", L"Oscuro" },
    { L"Light", L"Claro" },
    { L"High contrast", L"Alto contraste" },
    { L"Show info panel", L"Mostrar panel de información" },
    { L"Show grid", L"Mostrar cuadrícula" },
    { L"Remember playback position", L"Recordar la posición de reproducción" },
    { L"Resume where you left off", L"Continuar donde lo dejaste" },
    { L"Resumed at {}", L"Reanudado en {}" },
    { L"Selected", L"Seleccionado" },
    { L"Slideshow interval", L"Intervalo de la presentación" },
    { L"Slideshow every {} s", L"Presentación cada {} s" },
    { L"Slideshow interval", L"Intervalo de la presentación" },
    { L"seconds", L"segundos" },
    { L"About", L"Acerca de" },
    { L"About UnforgettableView", L"Acerca de UnforgettableView" },
    { L"Version {}", L"Versión {}" },
    { L"UnforgettableView is a native Windows media viewer.",
      L"UnforgettableView es un visor multimedia nativo para Windows." },
    { L"Keyboard shortcuts", L"Atajos de teclado" },
    { L"Shortcut: {}", L"Atajo: {}" },
    { L"Every command, with the key that runs it.",
      L"Todos los comandos, con la tecla que los ejecuta." },
    { L"A native Windows viewer for images, video, GIF and audio.",
      L"Un visor nativo para Windows de imágenes, vídeo, GIF y audio." },
    { L"Every frame, right where you want it.",
      L"Cada fotograma, justo donde quieres." },
    { L"Built with Win32, Direct2D, DirectWrite, WIC and libmpv.",
      L"Creado con Win32, Direct2D, DirectWrite, WIC y libmpv." },
    { L"Your files are only read, never edited.",
      L"Tus archivos solo se leen, nunca se editan." },
    { L"Press F1 for keyboard shortcuts.",
      L"Pulsa F1 para ver los atajos de teclado." },
    { L"Playback", L"Reproducción" },
    { L"Play or pause", L"Reproducir o pausar" },
    { L"Seek back 5 s", L"Retroceder 5 s" },
    { L"Seek forward 5 s", L"Avanzar 5 s" },
    { L"Previous or next file", L"Archivo anterior o siguiente" },
    { L"Zoom", L"Zoom" },
    { L"Fit or actual size", L"Ajustar o tamaño real" },
    { L"Next or previous tab", L"Pestaña siguiente o anterior" },
    { L"Close panel or fullscreen", L"Cerrar panel o pantalla completa" },
    { L"Pan", L"Desplazar" },
    { L"Mouse", L"Ratón" },
    { L"Open file in a new tab", L"Abrir archivo en una pestaña nueva" },
    { L"Play or pause (video)", L"Reproducir o pausar (vídeo)" },
    { L"Fullscreen (video)", L"Pantalla completa (vídeo)" },
    { L"Fit or actual size (images)", L"Ajustar o tamaño real (imágenes)" },
    { L"Zoom (images)", L"Zoom (imágenes)" },
    { L"Pan (images)", L"Desplazar (imágenes)" },
    { L"Click picture", L"Clic en la imagen" },
    { L"Double-click picture", L"Doble clic en la imagen" },
    { L"Wheel", L"Rueda" },
    { L"Drag", L"Arrastrar" },
    { L"Drag timeline", L"Arrastrar la línea de tiempo" },
    // Key names shown in the shortcut reference and as menu hints.
    { L"Space", L"Espacio" },
    { L"Left", L"Izquierda" },
    { L"Right", L"Derecha" },
    { L"Left / Right", L"Izquierda / Derecha" },
    { L"Up / Down", L"Arriba / Abajo" },
    { L"Del", L"Supr" },
    { L"PgUp / PgDn", L"RePág / AvPág" },
    // File dialogs and filters.
    { L"All supported media", L"Todo el contenido compatible" },
    { L"Images", L"Imágenes" },
    { L"Videos", L"Vídeos" },
    { L"Audio", L"Audio" },
    { L"All files", L"Todos los archivos" },
    { L"Open media", L"Abrir contenido" },
    { L"Select a file to open", L"Selecciona un archivo para abrir" },
    { L"Select a folder", L"Selecciona una carpeta" },
    // Formats and codecs.
    { L"JPEG image", L"Imagen JPEG" },
    { L"PNG image", L"Imagen PNG" },
    { L"GIF image", L"Imagen GIF" },
    { L"WebP image", L"Imagen WebP" },
    { L"AVIF image", L"Imagen AVIF" },
    { L"HEIC image", L"Imagen HEIC" },
    { L"SVG image", L"Imagen SVG" },
    { L"BMP image", L"Imagen BMP" },
    { L"TIFF image", L"Imagen TIFF" },
    { L"RAW image", L"Imagen RAW" },
    { L"MP3 audio", L"Audio MP3" },
    { L"WAV audio", L"Audio WAV" },
    { L"FLAC audio", L"Audio FLAC" },
    { L"OGG audio", L"Audio OGG" },
    { L"M4A audio", L"Audio M4A" },
    { L"MP4 video", L"Vídeo MP4" },
    { L"MKV video", L"Vídeo MKV" },
    { L"AVI video", L"Vídeo AVI" },
    { L"QuickTime video", L"Vídeo QuickTime" },
    { L"WebM video", L"Vídeo WebM" },
    { L"WMV video", L"Vídeo WMV" },
    { L"MPEG transport stream", L"Flujo de transporte MPEG" },
    { L"Unknown", L"Desconocido" },
    { L"{} file", L"Archivo {}" },
    { L"Del", L"Supr" },
    { L"Enter a file name.", L"Escribe un nombre de archivo." },
    { L"The file name is not valid.", L"El nombre del archivo no es válido." },
    { L"The file name contains characters that aren't allowed.",
      L"El nombre contiene caracteres no permitidos." },
    { L"The file could not be moved to the Recycle Bin.",
      L"No se pudo mover el archivo a la Papelera de reciclaje." },
    { L"The name is used in this folder only.", L"El nombre solo se usa en esta carpeta." },
    { L"Audio waveform", L"Forma de onda de audio" },
    { L"Media surface", L"Superficie del contenido" },
    { L"Playback position", L"Posición de reproducción" },
    { L"File associations", L"Asociaciones de archivos" },
    { L"Open with UnforgettableView", L"Abrir con UnforgettableView" },
    { L"Open folder in UnforgettableView", L"Abrir carpeta en UnforgettableView" },
    { L"Set as default for all types", L"Establecer como predeterminado para todos los tipos" },
    { L"Set UnforgettableView as default", L"Establecer UnforgettableView como predeterminado" },
    { L"Set as default", L"Establecer como predeterminado" },
    { L"Restore previous defaults", L"Restaurar predeterminados anteriores" },
    { L"Make UnforgettableView your default",
      L"UnforgettableView como predeterminado" },
    { L"Set UnforgettableView to open your photos, videos, GIFs and audio in one step. It will become the default for {} file types, and you can undo it at any time.",
      L"Establece UnforgettableView para abrir tus fotos, vídeos, GIF y audio en un solo paso. Será el predeterminado para {} tipos de archivo y puedes deshacerlo cuando quieras." },
    { L"UnforgettableView will open {} photo, video, GIF and audio file types. You can undo this from the More menu.",
      L"UnforgettableView abrirá {} tipos de archivo de foto, vídeo, GIF y audio. Puedes deshacerlo desde el menú Más." },
    { L"Windows has no supported bulk switch, so UnforgettableView records and verifies the same per-user choices Windows keeps. A major update may reset them.",
      L"Windows no ofrece un cambio masivo compatible, así que UnforgettableView registra y verifica las mismas elecciones por usuario que guarda Windows. Una actualización importante puede restablecerlas." },
    { L"UnforgettableView will stop being the default for {} file types, and the apps you used before will open them again.",
      L"UnforgettableView dejará de ser el predeterminado para {} tipos de archivo y volverán a abrirlos las aplicaciones que usabas antes." },
    { L"Only the choices saved the last time you set all file types are restored.",
      L"Solo se restauran las elecciones guardadas la última vez que estableciste todos los tipos." },
    { L"Applying default apps…", L"Aplicando aplicaciones predeterminadas…" },
    { L"Restoring default apps…", L"Restaurando aplicaciones predeterminadas…" },
    { L"UnforgettableView is now the default for {} file types.",
      L"UnforgettableView es ahora el predeterminado para {} tipos de archivo." },
    { L"Previous defaults restored for {} file types.",
      L"Se restauraron los valores predeterminados anteriores para {} tipos de archivo." },
    { L"Some file types could not be set", L"No se pudieron establecer algunos tipos" },
    { L"Some previous defaults could not be restored",
      L"Algunos valores no se restauraron" },
    { L"Windows kept {} of {} file types for another app.",
      L"Windows mantuvo {} de {} tipos de archivo con otra aplicación." },
    { L"Windows could not restore {} of {} file types.",
      L"Windows no pudo restaurar {} de {} tipos de archivo." },
    { L"Open Default apps to choose an app for the remaining types.",
      L"Abre Aplicaciones predeterminadas para elegir una aplicación para los tipos restantes." },
    { L"Later", L"Más tarde" },
    { L"Default apps", L"Aplicaciones predeterminadas" },
    { L"Windows controls which app opens each file type.",
      L"Windows controla qué aplicación abre cada tipo de archivo." },
    { L"Windows did not allow the change.", L"Windows no permitió el cambio." },
    { L"Windows did not provide the current user identity.",
      L"Windows no proporcionó la identidad del usuario actual." },
    { L"This Windows build uses a newer file association format.",
      L"Esta compilación de Windows usa un formato de asociación de archivos más reciente." },
    { L"Windows did not provide the association hash support.",
      L"Windows no proporcionó compatibilidad con el hash de asociaciones." },
    { L"Windows did not provide the machine identity.",
      L"Windows no proporcionó la identidad del equipo." },
    { L"Windows did not provide the association salt.",
      L"Windows no proporcionó la sal de asociaciones." },
    { L"Windows did not provide the association encoder on this build.",
      L"Windows no proporcionó el codificador de asociaciones en esta compilación." },
    { L"Windows has no existing file association choices to verify.",
      L"Windows no tiene asociaciones existentes que se puedan verificar." },
    { L"Windows uses a file association format this build cannot verify.",
      L"Windows usa un formato de asociación que esta compilación no puede verificar." },
    { L"Windows did not allow the file association change.",
      L"Windows no permitió cambiar la asociación de archivos." },
    { L"Windows did not provide a valid file association hash.",
      L"Windows no proporcionó un hash de asociación válido." },
    { L"Windows rejected the file association change.",
      L"Windows rechazó el cambio de asociación de archivos." },
    { L"Windows did not write the file association change.",
      L"Windows no escribió el cambio de asociación de archivos." },
    { L"Windows did not allow saving the previous defaults.",
      L"Windows no permitió guardar los valores predeterminados anteriores." },
    { L"No previous defaults were saved.", L"No se guardaron valores predeterminados anteriores." },
    { L"Open Default apps", L"Abrir Aplicaciones predeterminadas" },
    { L"Not now", L"Ahora no" },
    { L"UnforgettableView is now available in Open with and the Explorer context menu.",
      L"UnforgettableView ya aparece en Abrir con y en el menú contextual del Explorador." },
    { L"The file handler was removed.", L"Se eliminó el controlador de archivos." },
    { L"The application path is unavailable.", L"La ruta de la aplicación no está disponible." },
    { L"Windows could not record the file handler.",
      L"Windows no pudo registrar el controlador de archivos." },
    { L"Windows could not remove the file handler.",
      L"Windows no pudo quitar el controlador de archivos." },
    { L"View images, video, GIF and audio with frame-accurate playback.",
      L"Visualiza imágenes, vídeo, GIF y audio con reproducción precisa." },
};

} // namespace

std::wstring_view language_id(Language language) {
    switch (language) {
    case Language::System:
        return L"system";
    case Language::English:
        return L"en";
    case Language::Spanish:
        return L"es";
    }
    return L"system";
}

bool language_from_id(std::wstring_view id, Language& out) {
    if (id == L"system") {
        out = Language::System;
        return true;
    }
    if (id == L"en" || id == L"english") {
        out = Language::English;
        return true;
    }
    if (id == L"es" || id == L"spanish" || id == L"espanol" || id == L"español") {
        out = Language::Spanish;
        return true;
    }
    return false;
}

Language resolve_language(Language language) {
    if (language != Language::System) {
        return language;
    }
    const LANGID ui = GetUserDefaultUILanguage();
    return PRIMARYLANGID(ui) == LANG_SPANISH ? Language::Spanish : Language::English;
}

void set_language(Language language) {
    g_language.store(resolve_language(language), std::memory_order_relaxed);
}

Language language() {
    return g_language.load(std::memory_order_relaxed);
}

std::wstring tr(std::wstring_view english) {
    if (language() == Language::Spanish) {
        const auto found = kSpanish.find(english);
        if (found != kSpanish.end()) {
            return std::wstring(found->second);
        }
    }
    return std::wstring(english);
}

std::wstring tr(std::wstring_view english, std::initializer_list<std::wstring_view> arguments) {
    std::wstring text = tr(english);
    std::size_t position = 0;
    for (const std::wstring_view argument : arguments) {
        const std::size_t placeholder = text.find(L"{}", position);
        if (placeholder == std::wstring::npos) {
            break;
        }
        text.replace(placeholder, 2, argument);
        position = placeholder + argument.size();
    }
    return text;
}

std::wstring count_message(std::size_t count, std::wstring_view singular,
                           std::wstring_view plural) {
    if (count == 1) {
        return tr(singular);
    }
    return tr(plural, { std::to_wstring(count) });
}

} // namespace uf::core
