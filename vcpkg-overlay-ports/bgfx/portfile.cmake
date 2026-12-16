# bgfx 1.166 with the WebGPU renderer. vcpkg's own port is older (1.129), thus openblack keeps this port.
# The port builds bgfx with the third-party copies that come with this release (glslang, SPIRV-Tools,
# SPIRV-Cross and Tint for shaderc; lodepng, miniz, tinyexr and stb inside bimg). These are the versions that
# bgfx itself builds and tests. Only shaderc uses the shader libraries, and shaderc is a host tool.

if(VCPKG_TARGET_IS_WINDOWS)
  vcpkg_check_linkage(ONLY_STATIC_LIBRARY)
endif()

vcpkg_download_distfile(
  ARCHIVE_FILE
  URLS https://github.com/bkaradzic/bgfx.cmake/releases/download/v${VERSION}/bgfx.cmake.v${VERSION}.tar.gz
  FILENAME bgfx.cmake.v${VERSION}.tar.gz
  SHA512 3fb29796aecba66f13e1c8541897bf28317c7fc10455f796cc6b1a317ed48bafabfd1b36ae207b4af480b7bc535f211b198f1e7abc5c7c5210dd04c9cfac29eb
)

# Changes to the WebGPU renderer. Each one changes only the WebGPU renderer or only the Emscripten code, thus the other
# renderers stay the same. Each one can go upstream alone:
# - webgpu-emscripten-renderer-on: turn the renderer on for Emscripten (bgfx turns it off there by default).
# - webgpu-canvas-texture-each-frame: in the browser, get the canvas texture at the start of each frame. The browser
#   gives one texture for each task, and the texture is not valid after the task.
# - webgpu-canvas-texture-when-drawn: in the browser, the frame gets the canvas texture only when a pass draws into
#   the window. A frame with no draw into the window gets no texture, thus the browser keeps the last frame on the
#   canvas. Before, such a frame (as the frames that only make resources during a load) showed a black canvas.
# - webgpu-yield-in-read-loops: in the browser, a texture or buffer read gives control back to the browser while it
#   waits, because the map completes only then. The program must link with JSPI or Asyncify.
# - webgpu-unset-samplers: a sampler of the shader that the draw does not set gets a 1x1 black texture and a default
#   sampler. WebGPU needs an entry for each binding of the layout.
# - webgpu-missing-vertex-inputs: a vertex input that no stream gives takes only as many floats as the vertex holds.
# - webgpu-vertex-texture-caps: WebGPU can read textures in vertex shaders, thus the formats get the vertex flag.
# - webgpu-min-max-blend-factors: min and max blends get the factors one. They do not use the factors, but WebGPU
#   refuses other factors for them.
# - webgpu-occlusion-one-map: the occlusion queries copy their results into the readback buffer only while it is not
#   mapped, and map it once for each copy. A submit that used the mapped buffer was not valid, the browser dropped it,
#   and after some minutes of such frames the browser stopped the frames of the page.
# - webgpu-one-submit-per-frame: all passes of a frame go into one command buffer and one submit. A submit for each
#   pass cost a trip to the GPU process of the browser for each view, and the GPU waited between the submits.
# - webgpu-pipeline-prefetch: a new call, setPipelinePrefetch, starts the render pipelines of the next frames in the
#   background and leaves out the draws whose pipeline is not ready. The device makes these pipelines in parallel.
#   When the same pipelines are made again later, the device gives the ready ones from its cache. The game uses it
#   behind the loading screen, so that the first visit does not make each pipeline one at a time. The call and
#   getPipelinePrefetchPending are in the API of all renderers; the other renderers ignore them.
# - webgpu-prefetch-keep-pipelines: a pipeline that the prefetch made goes into the pipeline cache of the renderer
#   with its bind group layout. Thus the later draws use that pipeline and do not make it again. Safari compiles a
#   pipeline again when the same descriptor comes again (about half the time of a new pipeline).
# - webgpu-pipeline-key-by-layout: the key of a render pipeline in the cache has only the values of the texture
#   bindings that change its bind group layout (formats, view dimensions, the stencil read, an unbound stage), not the
#   texture and sampler handles. Before, a draw with another texture of the same format made a new pipeline. Each new
#   pipeline costs 30 to 60 ms in Safari, and the prefetch pipelines did not match the pipelines of the next frames:
#   Land 1 made about 1600 pipelines in place of fewer than 200, and the first frames took 52 s in Safari 27.
# - webgpu-instance-stream-layout: the list of vertex buffer layouts of a render pipeline has a place for the
#   instance data after the most vertex streams. Before, a draw with four vertex streams and instance data, as a
#   creature with its three variant meshes, wrote the instance layout after the end of the list, into other values
#   of the function. The pipeline then got an incorrect instance layout, or the pipeline cache got an incorrect key
#   and later stopped the program with a memory fault.
# - webgpu-uniform-reuse: a draw whose uniform values are the same as the last uniform block of the frame uses that
#   block again, and a draw does not set the bind group again when the pass has the same bind group and offsets.
#   Before, each draw wrote two 256-byte aligned blocks to the scratch buffer, and the frame wrote all of them to the
#   device. The values that the shaders read do not change.
# - webgpu-lose-device: a request to lose the device, for the tests of the recovery, destroys the WebGPU device and marks
#   the loss. The next frame then makes the device again, as after a loss that the browser reports.
# - webgpu-submit-recent-states: the submit keeps the last eight pipelines and bind groups of each view. A draw that
#   matches one of them does not calculate the hash again. A pipeline match compares only the binding values that
#   the pipeline key reads, thus a draw with other textures of the same formats uses the same pipeline. Before, only
#   the last draw counted, and about 45% of the draws on the 32-god map calculated the hash. Each stage keeps its last
#   uniform block, and a stage with the same values uses that block again. The submit does not set a vertex buffer
#   slot of the render pass again when the draw has the same buffer, offset and size in it. The frame statistics get
#   the time of the submit (before, the end time was the start time). The values that the shaders read and the draws
#   do not change.
# - webgpu-uniform-changes: a draw writes a uniform value only when its bytes are not the same as the current value.
#   The submit copies the program uniforms into the stage blocks only when a value or the program changed. On the
#   32-god map, 91% of the uniform values that the draws set are the same as before, and about 46% of the draws
#   change no value. The values that the shaders read do not change.
# - webgpu-bind-groups-per-resource: when a texture or a buffer is destroyed, only the cached bind groups that use it
#   are released. Before, each destroyed texture, buffer or frame buffer released all the cached bind groups, and the
#   next frame made all of its bind groups again. With 100 creatures, the render frames after such a destroy took 4 to
#   38 ms, and 42 to 44% of that time was the new bind groups (1.6% in the other frames). The game thread then waited
#   for the render thread at the end of its frame. A texture whose size changes also releases its bind groups, which
#   kept the old texture before. The textures and buffers that the draws use do not change.
# - webgpu-bind-groups-full-key: the bind group cache keeps the full key of each bind group (the bindings, the layout,
#   the uniform buffer and the sizes of the uniform blocks) and compares it when it finds a bind group. Before, the
#   cache found a bind group only by a 32-bit hash of the key, thus two keys with the same hash used the same bind
#   group (the textures of another draw). A reset of the renderer and a change of the wireframe mode release the
#   pipelines and their layouts, thus they now release the cached bind groups too: a new layout can get the address
#   of a released layout. The textures and buffers that the draws use do not change.
# - webgpu-pipeline-views-full-key: the render and compute pipeline caches and the texture view cache keep the full
#   key of each entry and compare it when they find an entry. A pipeline key is the bytes that make its hash; a
#   texture view key is the texture and the values of the view. Before, these caches found an entry only by a 32-bit
#   hash, thus two keys with the same hash used the same pipeline or texture view. The two bgfx caches (StateCacheLru
#   and StateCacheT) get a key type; the other renderers keep the 64-bit key. The hashes do not change.
# - webgpu-pipeline-layouts-safe-release: a pipeline that a full pipeline cache removes keeps its bind group layout
#   until the next submit starts. Then the renderer releases the cached bind groups that use that layout, and then
#   the layout. Before, the cache released the layout at once, and a new layout could get its address (the web
#   handles are table indexes), thus a draw could get a bind group of the released layout. A renderer reset and a
#   wireframe change release the bind groups after the pipelines. A debug build traces the number of the removals.
# - webgpu-shader-key-second-hash: the pipeline key identifies each shader by its 32-bit content hash, a second hash
#   (CRC-32) of the same values and the size of its code. Before, two shaders with the same content hash used the
#   same pipeline.
# - webgpu-canvas-size-change: in the browser, a frame whose canvas texture does not have the size of the swap chain
#   draws nothing into the window. The browser changes the size of the canvas on the render thread at the resize
#   event, and the render thread can then draw a frame that the game made before the resize. The depth and MSAA
#   textures of the swap chain then keep the old size. Before, the device refused the passes into the window and
#   the submit of the whole frame. The next reset configures the new size.
# A change to shaderc's ESSL output (the WebGL 2 shaders). It does not change the SPIR-V, WGSL, Metal or Direct3D
# shaders:
# - essl-no-inline: the ESSL shaders do not get the passes that inline functions. The inline of a function that
#   returns early makes a block that runs one time, which SPIRV-Cross writes as a do-while(false) loop. ANGLE on
#   Direct3D compiled the land shader with these loops for more than a minute, and Chrome then lost the context.
# A change to the OpenGL renderer (WebGL 2 in the browser):
# - gl-parallel-link: with KHR_parallel_shader_compile, the renderer does not wait for each shader compile and
#   program link when it makes them. The driver links in the background, and the first draw with a program reads
#   the link result. Thus the browser links the programs in parallel while the game loads its resources.
#   Without the extension, the renderer links as before.
# - gl-update-all-layers: an update of many layers of a texture array, without UNPACK_ROW_LENGTH (WebGL 2), copies
#   all the layers into its own buffer. Before, it copied only the first layer, and the other layers got bytes that
#   nobody wrote. The land gives its block textures to WebGL 2 in a small number of updates of many layers.
# - gl-link-at-first-use: in the browser without KHR_parallel_shader_compile (Firefox on Windows), the renderer links
#   each program at its first draw, not when it makes the program. It also does not read the compile results then.
#   Such a browser links one program at a time, and each read of a result waits for all the earlier links. Before,
#   the start of the renderer waited about 5 s for the links of all the programs. A program that no frame uses
#   is never linked. The pictures do not change.
# - gl-link-ahead: bgfx::linkProgramsAhead(max, wait) makes the next frame link, after its draws, up to max programs
#   that no frame used yet. With wait, the frame also reads the results of all the links that it started before.
#   bgfx::getProgramsNotLinked() gives the number of programs that wait for their first use. The game links them
#   behind the loading screen, thus the first draw of a program during play does not wait for a link of about 75 ms.
#   The other renderers have no such programs and do nothing.
# Changes to the Vulkan renderer:
# - vulkan-one-pipeline-cache: the renderer reads the application's kept pipeline cache one time, when it starts, and
#   makes all pipelines in that one cache. It gives the cache back one time, when it stops. Before, each new pipeline
#   read all of the kept cache, gave all of it back and merged it, which took 10 to 30 ms for each pipeline with a
#   cache of 30 MB and stopped the frame.
# - vulkan-descriptor-pools-each-kick: each new command buffer resets the descriptor pools of its frame in flight.
#   Before, only the start of a frame reset them. A kick for occlusion results, a screenshot or a readback also
#   moves to the next frame in flight. With three such kicks in each frame, the draws always used the pools that
#   no frame reset. These pools became full, and the driver then stopped the program with a memory fault.
# A change to the Direct3D 12 renderer only:
# - d3d12-upload-pages: buffer and texture updates of 1 MB or less copy from mapped 4 MB upload pages that the
#   command queue keeps. A full page is used again when the queue fence shows that the GPU is done with it.
#   Without this change, each update makes an upload resource and releases it later. That took 6 to 8 ms of each
#   frame on Land 1. Larger updates keep the old path. The same bytes are copied, thus the pictures stay the same.
# - d3d12-screenshot-frame: a screenshot of the window reads the buffer that the frame of the request drew into.
#   Without this change, the screenshot reads the buffer one place back in the ring. With three buffers, the index
#   wraps incorrectly from place 0, thus a screenshot showed the frame of the request or the frame before it, by
#   the number of frames that the window showed before. The wait before each flip had the same wrap.
# A change to the order of the draws, for all renderers. The game encodes some draws on many threads:
# - submit-order: an encoder can set the submit order of its next draws. Draws with equal sort keys and the draws of a
#   sequential view then render in that order, also when many encoders submit at the same time. Without it, that
#   order follows the thread that submits first. A frame in which no encoder sets an order sorts as before.
# - depth-ties-submit-order: a new call, setViewDepthTies, makes the draws of equal depth in a view sorted by depth
#   render in submit order. Without it, bgfx orders them by their blend state and program. The program indices
#   follow the order in which the programs were made, and that order is not the same in the web build. A view
#   without the call sorts as before.
# A change to the uniforms of the draws, for all renderers:
# - sampler-uniforms-gl-only: setTexture writes the sampler uniform (the texture stage) only for OpenGL, OpenGL ES
#   and the renderers that bgfx does not know as a renderer that ignores it. Vulkan, Direct3D 11 and 12, Metal and
#   WebGPU bind each texture by the register of the shader and do not read the value. On the 32-god map these
#   uniforms were about 35% of the uniforms of a frame. The textures and the values that the shaders read do not
#   change.
# A change to the encoder, for all renderers:
# - encoder-recent-binds: each encoder keeps the bind states of its last eight hashed draws. A draw with the same
#   textures and buffers as one of them uses that bind state and does not calculate the hash and search the map.
#   On the 32-god map with maximum detail, the hash was about 5% of the time of the game thread. The bind states
#   that the renderers read do not change.
# A change to the recovery from a lost device, for all renderers:
# - device-restore: when the device is lost, or when the application asks, the render thread makes the same
#   renderer again on the same window, and makes each live resource again with its handle. It keeps the data of
#   each create command, and copies the texture and dynamic buffer updates into kept copies. Before, a lost device
#   changed the renderer to the noop renderer for the remainder of the run. When the device cannot be made, the
#   frames go to the noop renderer and the renderer tries again after one second. The contents that only the GPU
#   wrote, as in render targets, are not kept: the application draws them again.
# A change to the resource commands, for all renderers:
# - defer-thread-resource-commands: a new call, deferResourceCommands, keeps the resource commands of the calling
#   thread for the next frame. While it is on, the creates and the updates of that thread go into the frame after
#   the next frame call, and its destroys run after that call. The game uses it with the "maximum detail" option:
#   one thread encodes a frame while the main thread prepares the next frame. A thread that does not call it does
#   not change. A second new call, shareApiThread, lets the encode thread use the encoder of the main thread while
#   the main thread does not draw, so that the encode makes no new encoders. A third new call, setBeforeFrame, gives
#   a function that each frame call does first: the game waits there for the end of the encode. A frame call also
#   ends the deferral of its thread.
# A change to the Vulkan renderer for a full graphics card:
# - vulkan-no-memory: when the card refuses memory, the renderer gives back the memory that it keeps, and then puts
#   the resource into the memory of the system. A buffer or a texture that gets no memory at all stays without an
#   object of the driver, with a line in the log, and its copies and draws are left out. Before, the renderer
#   recorded a copy to memory that was not there, and the driver then lost the device or crashed.
vcpkg_extract_source_archive(
  SOURCE_PATH
  ARCHIVE "${ARCHIVE_FILE}"
  PATCHES
    vulkan-one-pipeline-cache.patch
    webgpu-emscripten-renderer-on.patch
    webgpu-canvas-texture-each-frame.patch
    webgpu-canvas-texture-when-drawn.patch
    webgpu-yield-in-read-loops.patch
    webgpu-unset-samplers.patch
    webgpu-missing-vertex-inputs.patch
    webgpu-vertex-texture-caps.patch
    webgpu-min-max-blend-factors.patch
    webgpu-occlusion-one-map.patch
    webgpu-one-submit-per-frame.patch
    webgpu-pipeline-by-content.patch
    essl-no-inline.patch
    d3d12-upload-pages.patch
    d3d12-screenshot-frame.patch
    submit-order.patch
    device-restore.patch
    webgpu-pipeline-prefetch.patch
    webgpu-instance-stream-layout.patch
    webgpu-prefetch-keep-pipelines.patch
    webgpu-pipeline-key-by-layout.patch
    gl-parallel-link.patch
    gl-update-all-layers.patch
    webgpu-uniform-reuse.patch
    webgpu-lose-device.patch
    depth-ties-submit-order.patch
    vulkan-descriptor-pools-each-kick.patch
    webgpu-submit-recent-states.patch
    webgpu-uniform-changes.patch
    sampler-uniforms-gl-only.patch
    webgpu-bind-groups-per-resource.patch
    webgpu-bind-groups-full-key.patch
    webgpu-pipeline-views-full-key.patch
    webgpu-pipeline-layouts-safe-release.patch
    webgpu-shader-key-second-hash.patch
    gl-link-at-first-use.patch
    gl-link-ahead.patch
    webgpu-canvas-size-change.patch
    encoder-recent-binds.patch
    defer-thread-resource-commands.patch
    vulkan-no-memory.patch
)

# Replaces text in a file of the bgfx source. The build stops when the text is not there, so that a new bgfx
# release cannot drop a change without a message.
function(openblack_bgfx_replace file regex replacement)
  file(READ "${SOURCE_PATH}/${file}" _text)
  if(NOT _text MATCHES "${regex}")
    message(FATAL_ERROR "The bgfx source changed: '${regex}' is not in ${file}")
  endif()
  string(REGEX REPLACE "${regex}" "${replacement}" _text "${_text}")
  file(WRITE "${SOURCE_PATH}/${file}" "${_text}")
endfunction()

if(VCPKG_TARGET_IS_EMSCRIPTEN)
  # WebGL 2 has no 16-bit formats with the channel order of BGRA4 and BGR5A1, and a texture array needs a sized
  # format. Thus bgfx takes no 16-bit format as valid, and changes these textures to RGBA8 as it loads them.
  openblack_bgfx_replace(bgfx/src/renderer_gl.cpp
    "(case TextureFormat::R8: // Luminance\r?\n)([\t ]*case TextureFormat::(B5G6R5|R5G6B5|BGRA4|RGBA4|BGR5A1|RGB5A1):\r?\n)+"
    "\\1")
  # The web build loads resources on worker threads, as the desktop build does. bgfx keeps its locks only in its
  # multithreaded configuration, which bgfx.cmake turns off for Emscripten. The game draws on its own thread in
  # the web build (see Renderer.cpp), so bgfx starts no render thread there.
  openblack_bgfx_replace(CMakeLists.txt
    "cmake_dependent_option\\(BGFX_CONFIG_MULTITHREADED ([^\r\n]*) ON \"NOT CMAKE_SYSTEM_NAME STREQUAL Emscripten\" OFF\\)"
    "option(BGFX_CONFIG_MULTITHREADED \\1 ON)")

  if("webgpu" IN_LIST FEATURES)
    # The WebGPU renderer of this bgfx release compiles against a Dawn header of 2026-06-22. The emdawnwebgpu release
    # of the next day has the same structures and values; the emdawnwebgpu of the Emscripten SDK is older. The port
    # keeps that release in share/bgfx, and the bgfx target links it from there.
    vcpkg_download_distfile(EMDAWNWEBGPU_ARCHIVE
      URLS "https://github.com/google/dawn/releases/download/v20260623.191042/emdawnwebgpu_pkg-v20260623.191042.zip"
      FILENAME "emdawnwebgpu_pkg-v20260623.191042.zip"
      SHA512 f3649765536fa308cac31e36aaf819c1ce9a9f9f16e055f4419b8ac8617516b44bdd701461d25018a87cc1b7e7b8be860db338fdb7da9cd859d0019070667cdd
    )
    # emdawnwebgpu-timestamp-writes: the JavaScript bindings send "no timestamp write" as the number 4294967295. The
    # browser refuses it, and then loses each command buffer that has a timer query.
    # emdawnwebgpu-one-canvas-context: a surface that the renderer makes again for the same canvas, as after a lost
    # device, uses the WebGPU context that the canvas gave first. Firefox refuses a second getContext from a worker
    # after the browser releases a transferred copy of the canvas, and the error stopped the game.
    vcpkg_extract_source_archive(EMDAWNWEBGPU_PATH
      ARCHIVE "${EMDAWNWEBGPU_ARCHIVE}"
      PATCHES
        emdawnwebgpu-timestamp-writes.patch
        emdawnwebgpu-one-canvas-context.patch
    )
    openblack_bgfx_replace(cmake/bgfx/bgfx.cmake
      "target_link_options\\(bgfx PUBLIC \"--use-port=emdawnwebgpu\"\\)"
      "target_link_options(bgfx PUBLIC \"$<BUILD_INTERFACE:--use-port=${EMDAWNWEBGPU_PATH}/emdawnwebgpu.port.py>\" \"$<INSTALL_INTERFACE:--use-port=$<INSTALL_PREFIX>/share/bgfx/emdawnwebgpu_pkg/emdawnwebgpu.port.py>\")")
  endif()
endif()

vcpkg_check_features(
  OUT_FEATURE_OPTIONS FEATURE_OPTIONS
  FEATURES
    tools         BGFX_BUILD_TOOLS
    multithreaded BGFX_CONFIG_MULTITHREADED
    webgpu        BGFX_CONFIG_RENDERER_WEBGPU
)

if(VCPKG_TARGET_IS_EMSCRIPTEN)
  list(APPEND FEATURE_OPTIONS -DBGFX_CONFIG_MULTITHREADED=ON)
endif()

# shaderc loads the DirectX shader compiler at run time to make the Direct3D 12 shaders. The bgfx release has no
# Windows copy of it, thus the port downloads the release that vcpkg's directx-dxc port uses, and puts it where the
# bgfx build expects it. The port does not use directx-dxc itself, because that port puts release files in the debug
# folders.
if("tools" IN_LIST FEATURES AND VCPKG_TARGET_IS_WINDOWS)
  vcpkg_download_distfile(DXC_ARCHIVE
    URLS "https://github.com/microsoft/DirectXShaderCompiler/releases/download/v1.8.2505.1/dxc_2025_07_14.zip"
    FILENAME "dxc_2025_07_14.zip"
    SHA512 69dd74ee2bc8a7ac569fa71351209412f74ef901c58dc59d413277e3129ce78d31dbca0996c2910048bfd0575e7a10655d89d361b5a2ed2963c831385711380f
  )
  vcpkg_extract_source_archive(DXC_PATH ARCHIVE "${DXC_ARCHIVE}" NO_REMOVE_ONE_LEVEL)
  file(COPY "${DXC_PATH}/bin/x64/dxcompiler.dll" "${DXC_PATH}/bin/x64/dxil.dll"
    DESTINATION "${SOURCE_PATH}/bgfx/tools/bin/windows")
endif()

if(VCPKG_LIBRARY_LINKAGE STREQUAL dynamic)
  set(BGFX_LIBRARY_TYPE "SHARED")
else()
  set(BGFX_LIBRARY_TYPE "STATIC")
endif()

vcpkg_cmake_configure(
  SOURCE_PATH "${SOURCE_PATH}"
  OPTIONS
    -DBGFX_LIBRARY_TYPE=${BGFX_LIBRARY_TYPE}
    -DBGFX_AMALGAMATED=ON
    -DBGFX_BUILD_EXAMPLES=OFF
    -DBGFX_BUILD_TOOLS_GEOMETRY=OFF
    -DBGFX_BUILD_TOOLS_TEXTURE=OFF
    -DBGFX_CONFIG_VIDEO=OFF
    -DBGFX_OPENGLES_VERSION=30
    "-DBGFX_ADDITIONAL_TOOL_PATHS=${CURRENT_INSTALLED_DIR}/../${HOST_TRIPLET}/tools/bgfx"
    ${FEATURE_OPTIONS}
  OPTIONS_DEBUG
    -DBGFX_BUILD_TOOLS=OFF
)

vcpkg_cmake_install()
vcpkg_cmake_config_fixup(CONFIG_PATH "lib/cmake/${PORT}")
vcpkg_copy_pdbs()

if("tools" IN_LIST FEATURES)
  vcpkg_copy_tools(TOOL_NAMES bin2c shaderc AUTO_CLEAN)
  # shaderc finds the DirectX shader compiler next to its own file.
  foreach(_runtime dxcompiler.dll libdxcompiler.so)
    if(EXISTS "${CURRENT_PACKAGES_DIR}/bin/${_runtime}")
      file(RENAME "${CURRENT_PACKAGES_DIR}/bin/${_runtime}" "${CURRENT_PACKAGES_DIR}/tools/${PORT}/${_runtime}")
    endif()
  endforeach()
  if(VCPKG_TARGET_IS_WINDOWS)
    file(COPY "${SOURCE_PATH}/bgfx/tools/bin/windows/dxil.dll" DESTINATION "${CURRENT_PACKAGES_DIR}/tools/${PORT}")
  endif()
endif()

if(VCPKG_TARGET_IS_EMSCRIPTEN AND "webgpu" IN_LIST FEATURES)
  file(COPY "${EMDAWNWEBGPU_PATH}/" DESTINATION "${CURRENT_PACKAGES_DIR}/share/${PORT}/emdawnwebgpu_pkg")
endif()

vcpkg_install_copyright(
  FILE_LIST "${CURRENT_PACKAGES_DIR}/share/licences/${PORT}/LICENSE"
  COMMENT [[
bgfx includes third-party components which are subject to specific license
terms. Check the sources for details.
]])

file(REMOVE_RECURSE
  "${CURRENT_PACKAGES_DIR}/share/licences"
  "${CURRENT_PACKAGES_DIR}/debug/include"
  "${CURRENT_PACKAGES_DIR}/debug/share"
)
if(VCPKG_LIBRARY_LINKAGE STREQUAL static)
  file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/bin" "${CURRENT_PACKAGES_DIR}/debug/bin")
endif()
