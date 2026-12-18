# eacp_models_web_single_page(<target>)
#
# On the web (Emscripten), adds <target>-page, not part of all, which writes
# <target>.html to EACP_MODELS_WEB_PAGES_DIRECTORY (default <build>/WebPages):
# eacp's own page for the app, <target>.html beside <target>.js, with the
# script inside it (WebPages/SinglePage.mjs, run with the toolchain's node).
# The script carries the wasm and whatever the app embeds, so the one file is
# the whole app, for any static host or a file:// URL. A Debug page is around
# 100 MB, a Release one a few. Needs EACP_WEB_SINGLE_FILE (eacp's default),
# and does nothing without it or off the web.
#
# eacp_models_web_write_page_index(<title>)
#
# Writes index.html to EACP_MODELS_WEB_PAGES_DIRECTORY, linking every page
# eacp_models_web_single_page made so far under its app's DISPLAY_NAME and
# DESCRIPTION, and adds web-pages, which builds them all.

set(EACP_MODELS_WEB_SINGLE_PAGE_SCRIPT "${CMAKE_CURRENT_LIST_DIR}/WebPages/SinglePage.mjs")

if (NOT EACP_MODELS_WEB_PAGES_DIRECTORY)
    set(EACP_MODELS_WEB_PAGES_DIRECTORY "${PROJECT_BINARY_DIR}/WebPages")
endif ()

function(eacp_models_web_single_page target)
    if (NOT EMSCRIPTEN OR NOT EACP_WEB_SINGLE_FILE)
        return()
    endif ()

    if (NOT CMAKE_CROSSCOMPILING_EMULATOR)
        message(FATAL_ERROR "eacp_models_web_single_page(${target}): no node "
                "(CMAKE_CROSSCOMPILING_EMULATOR) to write the page with")
    endif ()

    set(page "$<TARGET_FILE_DIR:${target}>/$<TARGET_FILE_BASE_NAME:${target}>.html")
    set(output "${EACP_MODELS_WEB_PAGES_DIRECTORY}/${target}.html")

    add_custom_command(OUTPUT "${output}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory
            "${EACP_MODELS_WEB_PAGES_DIRECTORY}"
            COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR}
            "${EACP_MODELS_WEB_SINGLE_PAGE_SCRIPT}"
            "${page}" "$<TARGET_FILE:${target}>" "${output}"
            DEPENDS ${target} "${page}" "${EACP_MODELS_WEB_SINGLE_PAGE_SCRIPT}"
            COMMENT "Writing ${target} as one page"
            VERBATIM)

    add_custom_target(${target}-page DEPENDS "${output}")
    set_property(GLOBAL APPEND PROPERTY EACP_MODELS_WEB_PAGES ${target})
endfunction()

function(eacp_models_web_html_escape out_var text)
    string(REPLACE "&" "&amp;" text "${text}")
    string(REPLACE "<" "&lt;" text "${text}")
    string(REPLACE ">" "&gt;" text "${text}")
    string(REPLACE "\"" "&quot;" text "${text}")
    set(${out_var} "${text}" PARENT_SCOPE)
endfunction()

function(eacp_models_web_write_page_index title)
    get_property(apps GLOBAL PROPERTY EACP_MODELS_WEB_PAGES)

    if (NOT apps)
        return()
    endif ()

    eacp_models_web_html_escape(title "${title}")
    set(entries "")

    foreach (app IN LISTS apps)
        get_target_property(name ${app} MACOSX_BUNDLE_BUNDLE_NAME)
        get_target_property(description ${app} EACP_APP_DESCRIPTION)

        if (NOT name)
            set(name "${app}")
        endif ()

        if (NOT description)
            set(description "")
        endif ()

        eacp_models_web_html_escape(name "${name}")
        eacp_models_web_html_escape(description "${description}")
        string(APPEND entries "    <li><a href=\"${app}.html\">${name}</a>"
                "<p>${description}</p></li>\n")
    endforeach ()

    file(WRITE "${EACP_MODELS_WEB_PAGES_DIRECTORY}/index.html" "<!DOCTYPE html>
<html lang=\"en\">
<head>
<meta charset=\"utf-8\">
<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">
<title>${title}</title>
<style>
:root { color-scheme: light dark; font-family: system-ui, sans-serif; }
body { max-width: 48rem; margin: 2rem auto; padding: 0 1rem; line-height: 1.4; }
ul { list-style: none; padding: 0; }
li { margin: 0 0 1.25rem; }
a { font-size: 1.15rem; font-weight: 600; }
p { margin: 0.25rem 0 0; opacity: 0.8; }
</style>
</head>
<body>
<h1>${title}</h1>
<p>Each demo is one self-contained page. They draw with WebGPU, so they need a
browser that has it.</p>
<ul>
${entries}</ul>
</body>
</html>
")

    list(TRANSFORM apps APPEND -page OUTPUT_VARIABLE pages)
    add_custom_target(web-pages DEPENDS ${pages})
endfunction()
