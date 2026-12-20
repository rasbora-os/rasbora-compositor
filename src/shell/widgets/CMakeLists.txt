add_library(cutefish-shell-widgets STATIC
    battery_widget.cpp
    calendar_widget.cpp
    clock_widget.cpp
    folder_chooser.cpp
    folder_chooser.h
    monitor_widget.cpp
    photo_library.cpp
    photo_library.h
    photo_widget.cpp
    system_stats.cpp
    system_stats.h
    widget_batteries.cpp
    widget_batteries.h
    widget_catalog.cpp
    widget_catalog.h
    widget_dates.cpp
    widget_dates.h
    widget_layout.cpp
    widget_layout.h
    widget_view.cpp
    widget_view.h
)
target_link_libraries(cutefish-shell-widgets PUBLIC cutefish-shell-common Cutefish::UPowerClient)
