.PHONY: rebuild rebuild_run run tests

rebuild:
	rm -rf build
	cmake -S . -B build
	cmake --build build

rebuild_run: rebuild
	./build/smart_pointers_app

run:
	./build/smart_pointers_app

tests:
	./build/unit_tests

clean:
	rm -rf build
