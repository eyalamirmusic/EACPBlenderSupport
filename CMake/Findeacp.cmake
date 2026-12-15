include(CPM)

# eacp's develop branch, under the CPM name every eacp consumer uses, so
# -DCPM_eacp_SOURCE=$HOME/Code/eacp (or a workspace's sibling checkout) builds a
# local tree instead, and a dependency that fetches eacp itself shares this copy.
# The WebView module pulls in WKWebView / WebView2 and a Node toolchain for its
# schema codegen, none of which this project uses. Only the eacp targets this
# project links are built, not every library and tool eacp defines.
CPMAddPackage(
        NAME eacp
        GITHUB_REPOSITORY eyalamirmusic/eacp
        GIT_TAG develop
        EXCLUDE_FROM_ALL YES
        OPTIONS
            "EACP_BUILD_WEBVIEW OFF")
