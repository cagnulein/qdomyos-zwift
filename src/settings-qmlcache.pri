# The two largest settings pages (settings.qml about 1.1 MB, settings-tiles.qml about 285 KB)
# are compiled at build time: otherwise their first open after an install or an update compiles
# them right then and the app freezes (for seconds with settings.qml). The engine takes a unit
# compiled ahead by its qrc path before the source (QQmlTypeLoader::getType, Qt 5.15).
# Not CONFIG += qtquickcompiler: it removes every .qml and .js file from the resources, and the
# settings search reads qrc:/settings.qml as text, the charts read the templates in
# inner_templates/. So the pages stay in qml.qrc, at the same paths as in settings-qmlcache.qrc,
# which only lists them for qmlcachegen: the qrc path of each page and the loader (not a resource).
# The source in qml.qrc is also what the engine falls back to when the compiled unit does not
# match the Qt version (no error then, the page is compiled at run time as before).
# Adding a page: the same file in SETTINGS_QMLCACHE_FILES and in settings-qmlcache.qrc (missing
# in the first, the link fails; missing in the second, qmlcachegen fails), and in qml.qrc.
# iOS builds from the committed Xcode project, not from this file: the new qmlcache_<page>_qml.cpp
# goes into its target next to settings_qmlcache_loader.cpp (missing there, the iOS link fails),
# and a qmlcachegen line for it into build-qrc-qml.sh (the local iOS build).
# Do not combine with CONFIG += qtquickcompiler: both would define the same compiled units.
SETTINGS_QMLCACHE_QRC = $$PWD/settings-qmlcache.qrc
SETTINGS_QMLCACHE_FILES = $$PWD/settings.qml $$PWD/settings-tiles.qml
qtPrepareTool(SETTINGS_QMLCACHEGEN, qmlcachegen)

settings_qmlcache.input = SETTINGS_QMLCACHE_FILES
settings_qmlcache.output = qmlcache_${QMAKE_FILE_BASE}_qml$${first(QMAKE_EXT_CPP)}
settings_qmlcache.commands = $$SETTINGS_QMLCACHEGEN --resource=$$shell_quote($$SETTINGS_QMLCACHE_QRC) -o ${QMAKE_FILE_OUT} ${QMAKE_FILE_IN}
settings_qmlcache.depends = $$SETTINGS_QMLCACHE_QRC
settings_qmlcache.name = qmlcachegen ${QMAKE_FILE_IN}
settings_qmlcache.variable_out = GENERATED_SOURCES
settings_qmlcache.dependency_type = TYPE_C

# registers the compiled pages with the engine at start-up; the output name has to end with
# qmlcache_loader.cpp, that is how qmlcachegen knows it writes the loader
settings_qmlcache_loader.input = SETTINGS_QMLCACHE_QRC
settings_qmlcache_loader.output = settings_qmlcache_loader.cpp
settings_qmlcache_loader.commands = $$SETTINGS_QMLCACHEGEN --resource-file-mapping=$$shell_quote($$SETTINGS_QMLCACHE_QRC) -o ${QMAKE_FILE_OUT} ${QMAKE_FILE_IN}
settings_qmlcache_loader.name = qmlcachegen loader ${QMAKE_FILE_IN}
settings_qmlcache_loader.variable_out = SOURCES
settings_qmlcache_loader.dependency_type = TYPE_C
settings_qmlcache_loader.CONFIG = combine

# rebuilt by a new qmlcachegen (another Qt), as qtquickcompiler.prf does
unix {
    settings_qmlcache.depends += $$SETTINGS_QMLCACHEGEN
    settings_qmlcache_loader.depends += $$SETTINGS_QMLCACHEGEN
}

QMAKE_EXTRA_COMPILERS += settings_qmlcache settings_qmlcache_loader
