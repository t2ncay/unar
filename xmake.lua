set_project("unar")
set_version("0.1.0")
set_languages("c++23")

add_rules("mode.debug", "mode.release")

if is_mode("release") then
    set_optimize("fastest")
end

-- Core static library (zero external dependencies)
target("unar_core")
    set_kind("static")
    add_includedirs("include", {public = true})
    add_files("src/*.cpp")
    if is_plat("windows") then
        add_cxflags("/W4")
    else
        add_cxflags("-Wall", "-Wextra")
    end

-- Single unified CLI executable: unar.exe
target("unar")
    set_kind("binary")
    add_deps("unar_core")
    add_files("main.cpp")