set(ES_CARS ${PROJECT_SOURCE_DIR}/libs/cars/models)  # (the submodule chalkwalk-cars: car_<body>.glb)
add_library(es_race_sim STATIC sim/Track.cpp sim/RoadHeat.cpp sim/CarModel.cpp
    sim/CarStyle.cpp sim/Scenery.cpp sim/Television.cpp sim/Terrain.cpp sim/Standing.cpp sim/SceneryLight.cpp sim/Strewn.cpp sim/PressedTurf.cpp sim/Wake.cpp sim/Cones.cpp sim/EchoWalls.cpp sim/GroundLight.cpp sim/WheelShade.cpp sim/Countryside.cpp sim/LapTimer.cpp sim/Medals.cpp sim/AutoGears.cpp sim/Guide.cpp sim/Replay.cpp sim/PaceNotes.cpp sim/StartLights.cpp sim/Textures.cpp sim/ContactShadow.cpp sim/Debris.cpp sim/DustPlume.cpp sim/Daylight.cpp sim/SkyTable.cpp sim/Floodlights.cpp sim/Oil.cpp sim/TrackWater.cpp sim/TrackRubber.cpp sim/OldMarks.cpp sim/Mirror.cpp sim/Livery.cpp sim/RacingLine.cpp sim/FineKeys.cpp sim/Touch.cpp sim/Driver.cpp sim/DriftDriver.cpp sim/TrailDriver.cpp sim/DriftZones.cpp sim/Racecraft.cpp sim/Field.cpp sim/Parts.cpp sim/GlassCrumbs.cpp sim/DialScale.cpp sim/DialFace.cpp sim/NumberPlate.cpp sim/Badges.cpp sim/People.cpp sim/LampPod.cpp sim/RollCage.cpp sim/SkidPlate.cpp sim/Head.cpp sim/Airbag.cpp sim/WetGlass.cpp)
target_include_directories(es_race_sim PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/sim)
target_include_directories(es_race_sim PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party)
target_link_libraries(es_race_sim PUBLIC chalkwalk::vehicle es::core PRIVATE nlohmann_json::nlohmann_json)
target_compile_options(es_race_sim PRIVATE $<IF:$<CXX_COMPILER_ID:MSVC>,/W3,-Wall;-Wextra>)

if(NOT EMSCRIPTEN)
  find_package(Threads REQUIRED)
  add_executable(es-race-laps laps.cpp)
  target_link_libraries(es-race-laps PRIVATE es_race_sim Threads::Threads)
  target_compile_definitions(es-race-laps PRIVATE ES_PRESET_DIR="${ENGINESOUND_PRESET_DIR}" ES_RACE_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets" ES_CAR_DIR="${ES_CARS}")
endif()

if(EMSCRIPTEN)
  # the browser version (ROADMAP, G8): WebGL 2, the sound in an audio worklet, everything else on one thread.
  # Its files are gathered in web-assets/, so that nothing but what the game reads is packed
  set(W ${CMAKE_CURRENT_BINARY_DIR}/web-assets)
  configure_file(${PROJECT_SOURCE_DIR}/web/isolate.js ${CMAKE_CURRENT_BINARY_DIR}/isolate.js COPYONLY)
  configure_file(${CMAKE_CURRENT_SOURCE_DIR}/assets/splash.jpg ${CMAKE_CURRENT_BINARY_DIR}/splash.jpg COPYONLY)  # (the page's own)
  configure_file(${CMAKE_CURRENT_SOURCE_DIR}/assets/logo.svg ${CMAKE_CURRENT_BINARY_DIR}/logo.svg COPYONLY)
  add_custom_target(es_race_web_assets
    COMMAND ${CMAKE_COMMAND} -E make_directory ${W}/assets/textures ${W}/assets/fonts
    COMMAND sh -c "python3 ${PROJECT_SOURCE_DIR}/tools/web-models ${CMAKE_CURRENT_SOURCE_DIR}/assets ${W}/assets ${CMAKE_CURRENT_BINARY_DIR}/late && python3 ${PROJECT_SOURCE_DIR}/tools/web-models ${ES_CARS} ${W}/assets ${CMAKE_CURRENT_BINARY_DIR}/late && cp -u ${CMAKE_CURRENT_SOURCE_DIR}/assets/stars.txt ${CMAKE_CURRENT_SOURCE_DIR}/assets/reference_laps.txt ${CMAKE_CURRENT_SOURCE_DIR}/assets/trail_times.txt ${CMAKE_CURRENT_SOURCE_DIR}/assets/times_to_beat.txt ${CMAKE_CURRENT_SOURCE_DIR}/assets/buildings.light ${W}/assets/ && python3 ${PROJECT_SOURCE_DIR}/tools/web-textures ${CMAKE_CURRENT_SOURCE_DIR}/assets/textures ${W}/assets/textures ${CMAKE_CURRENT_BINARY_DIR}/textures && cp -u ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/* ${W}/assets/fonts/ && cp -ru ${ENGINESOUND_PRESET_DIR} ${W}/ && python3 ${PROJECT_SOURCE_DIR}/tools/web-late ${ENGINESOUND_PRESET_DIR} ${W} ${CMAKE_CURRENT_BINARY_DIR}/late"
    VERBATIM)
  add_executable(es-race main.cpp Hud.cpp Game.cpp Render.cpp)
  add_dependencies(es-race es_race_web_assets)
  target_link_libraries(es-race PRIVATE es_race_sim chalkwalk::enginesound_audio imgui SDL3::SDL3-static)
  target_compile_options(es-race PRIVATE $<IF:$<CXX_COMPILER_ID:MSVC>,/W3,-Wall;-Wextra>)
  target_compile_definitions(es-race PRIVATE ES_PRESET_DIR="/presets" ES_RACE_ASSET_DIR="/assets" ES_CAR_DIR="/assets")
  set_target_properties(es-race PROPERTIES OUTPUT_NAME "index" SUFFIX ".html" LINK_DEPENDS ${PROJECT_SOURCE_DIR}/web/race.html)
  target_link_options(es-race PRIVATE
    -sAUDIO_WORKLET=1 -sWASM_WORKERS=1 -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2
    -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=805306368 -sMAXIMUM_MEMORY=4294967296 -sSTACK_SIZE=8388608
    -lidbfs.js -sEXPORTED_RUNTIME_METHODS=callMain,ENV,FS,IDBFS,addRunDependency,removeRunDependency,HEAPU8,UTF8ToString -sMINIFY_HTML=0
    "SHELL:--preload-file ${W}/assets@/assets" "SHELL:--preload-file ${W}/presets@/presets"
    "SHELL:--shell-file ${PROJECT_SOURCE_DIR}/web/race.html")
elseif(ES_BUILD_APP)
  find_package(OpenGL REQUIRED)
  add_executable(es-race main.cpp Hud.cpp Game.cpp Render.cpp GlLoad.cpp)
  target_link_libraries(es-race PRIVATE es_race_sim chalkwalk::enginesound_audio imgui SDL3::SDL3-static OpenGL::GL)
  set_target_properties(es-race PROPERTIES OUTPUT_NAME cold-intake)
  if(WIN32)  # its icon, UTF-8 file names, and no console window behind the game
    enable_language(RC)
    target_sources(es-race PRIVATE windows/cold-intake.rc)
    set_target_properties(es-race PROPERTIES WIN32_EXECUTABLE ON)
  endif()
  target_compile_options(es-race PRIVATE $<IF:$<CXX_COMPILER_ID:MSVC>,/W3,-Wall;-Wextra>)
  target_compile_definitions(es-race PRIVATE ES_PRESET_DIR="${ENGINESOUND_PRESET_DIR}"
    ES_RACE_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets" ES_CAR_DIR="${ES_CARS}")

  # a folder to give away: the program, and what it reads in data/ beside it (Where.h)
  include(GNUInstallDirs)
  install(TARGETS es-race RUNTIME DESTINATION . BUNDLE DESTINATION .)
  install(DIRECTORY assets/ DESTINATION data/assets
    FILES_MATCHING PATTERN "*.glb" PATTERN "*.light" PATTERN "*.voice" PATTERN "*.txt" PATTERN "*.png" PATTERN "*.jpg" PATTERN "*.ttf" PATTERN "*.otf")
  install(DIRECTORY ${ES_CARS}/ DESTINATION data/assets FILES_MATCHING PATTERN "*.glb")
  install(DIRECTORY ${ENGINESOUND_PRESET_DIR}/ DESTINATION data/presets FILES_MATCHING PATTERN "*.json" PATTERN "*.esd")
  install(FILES ${PROJECT_SOURCE_DIR}/LICENSE ${PROJECT_SOURCE_DIR}/THIRDPARTY.md ${PROJECT_SOURCE_DIR}/README.md DESTINATION .)
endif()
