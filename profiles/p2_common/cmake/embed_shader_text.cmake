# Embeds a generated HLSL shader source file as a C++ raw-string header.
if(NOT DEFINED IN_FILE OR NOT DEFINED OUT_FILE OR NOT DEFINED VAR_NAME)
    message(FATAL_ERROR "Usage: -DIN_FILE=... -DOUT_FILE=... -DVAR_NAME=...")
endif()
file(READ "${IN_FILE}" _content)
file(WRITE "${OUT_FILE}"
"#pragma once\n"
"// Auto-generated from GLSL source via spirv-cross. Do not edit by hand.\n"
"inline constexpr const char *${VAR_NAME} = R\"P2SHD(\n${_content}\n)P2SHD\";\n")
