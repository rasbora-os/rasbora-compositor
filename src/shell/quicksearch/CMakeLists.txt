add_library(cutefish-shell-quicksearch STATIC
    agent_conversation.cpp
    agent_conversation.h
    agent_history.cpp
    agent_history.h
    agent_opencode.cpp
    agent_opencode.h
    agent_resume.cpp
    agent_resume.h
    agent_search.cpp
    calculator.cpp
    calculator.h
    quick_search_model.cpp
    quick_search_model.h
    search_text.cpp
    search_text.h
    settings_pages.cpp
    settings_pages.h
)
target_link_libraries(cutefish-shell-quicksearch PUBLIC cutefish-shell-common PRIVATE PkgConfig::Zstd PkgConfig::Sqlite3)
