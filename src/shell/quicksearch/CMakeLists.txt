add_library(cutefish-shell-quicksearch STATIC
    calculator.cpp
    calculator.h
    quick_search_model.cpp
    quick_search_model.h
    search_text.cpp
    search_text.h
    settings_pages.cpp
    settings_pages.h
)
target_link_libraries(cutefish-shell-quicksearch PUBLIC cutefish-shell-common)
