# i3c_emul Zephyr module build: the emulated controller and LPS28DFW target,
# built when devicetree enables an adafruit,i3c-emul node (native_sim).

if(CONFIG_I3C_ADAFRUIT_EMUL)
  zephyr_library()
  zephyr_library_sources(src/i3c_emul.c)
endif()
