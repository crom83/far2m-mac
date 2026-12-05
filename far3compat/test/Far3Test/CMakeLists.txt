# Far3Test: a FAR3 plugin that checks the far3compat adapter (see Far3Test.cpp).
far3_add_plugin(Far3Test
	SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/Far3Test.cpp
	DEF ${CMAKE_CURRENT_SOURCE_DIR}/Far3Test.def
	LANG ${CMAKE_CURRENT_SOURCE_DIR}/Far3Teste.lng ${CMAKE_CURRENT_SOURCE_DIR}/Far3Testr.lng)
