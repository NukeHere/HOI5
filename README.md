# HOI5

HOI5 is a native C++ project. The historical Python implementation is available in Git history.

## Native build

Open the repository root as a CMake project in CLion, or use a configured
C++ toolchain and CMake:

```powershell
cmake -S . -B build/cpp
cmake --build build/cpp --config Release
ctest --test-dir build/cpp -C Release --output-on-failure
```

The first configuration fetches SFML 3. The build copies the reference scenario and the
game resources from `H5_CPP/runtime` alongside the executable.

New Game generates terrain, deposits, starting borders and capitals in C++. Rendering and camera input run in SFML. Arrows pan, right or middle drag moves the
camera, and the wheel zooms at the cursor.

Space pauses the simulation, 1–5 set its speed, and Escape opens the pause menu.
Left click selects a friendly division. Right click orders it to move on land
or claim neutral land. The time controls also work by mouse.
The map layers button toggles the supply overlay. The toolbar opens the native economy, resources, trade, construction, diplomacy and recruitment panels. The aviation panel forms wings from reserves and assigns targets or rebases them with a right click.
