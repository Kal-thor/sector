set(BUILD_SHARED_LIBS ON) # plugins must be loadable modules
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/plugins)
set(KDE_INSTALL_PLUGINDIR ${CMAKE_INSTALL_LIBDIR}/qt6/plugins)
find_package(Plasma REQUIRED)
find_package(KF6CoreAddons REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS DBus Gui)
kcoreaddons_add_plugin(sector_draw SOURCES fencedraw.cpp INSTALL_NAMESPACE "plasma/containmentactions")
set_target_properties(sector_draw PROPERTIES OUTPUT_NAME io.github.kal_thor.sector.draw PREFIX "")
target_link_libraries(sector_draw Plasma::Plasma Qt6::DBus Qt6::Gui)
