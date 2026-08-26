# tests

Programmes de vérification écrits pendant l'application de [../code-review.md](../code-review.md)
et de [../code-review-2.md](../code-review-2.md).
Chacun est un exécutable autonome : il renvoie **0** s'il passe, **1** s'il échoue, et
**77** (convention CTest pour « ignoré ») si aucun contexte OpenGL n'est disponible.

Ils ne sont **pas encore câblés dans CMake** — voir le point 2 de [../todo.md](../todo.md).

## Lancer

Depuis la racine du dépôt, après un build normal :

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j"$(nproc)"

for f in tests/*.cpp; do
    n=$(basename "$f" .cpp)
    g++ -std=c++23 -Wall -Wextra -o "build/$n" "$f" \
        -Iengine/include -Ilibs/glad/include -Ilibs/glfw-3.5.1/include \
        build/engine/libengine.a build/libs/glad/libglad.a \
        build/libs/glfw-3.5.1/src/libglfw3.a build/libs/stb/libstb.a \
        -lGL -lX11 -lpthread -ldl -lm
    "build/$n"; echo "$n -> $?"
done
```

## Ce que chacun couvre

| Fichier | Écran | Couvre |
|---|---|---|
| `TransformPoint2D.cpp` | non | `transformPoint2D` donne exactement le produit 4x4 général |
| `TransformCache.cpp` | non | Le cache de `Transformable` suit les sept mutateurs, comparé à un oracle non caché |
| `ViewProjectionInverse.cpp` | non | `VP · VP⁻¹ == identité` (dans les deux ordres) sur 162 vues ; convention écran (centre → origine du clip, coin haut-gauche → `(-1, +1)`) ; vue dégénérée → identité des deux côtés |
| `NoClearRendering.cpp` | oui | Le rendu est correct sans appel à `clear()` |
| `DrawOrder.cpp` | oui | Ordre de dessin batch / shader personnalisé / cercle ; `setView` vide le lot avec la vue *précédente* ; les slots relâchent leurs textures après le vidage |
| `VertexAttributes.cpp` | oui | Attributs `Int` et `Bool` transmis par `glVertexAttribIPointer` ; stride cohérent avec `sizeof` |
| `DefaultView.cpp` | oui | `getDefaultView`, aller-retour de vue, rendu correct après retour |
| `RenderWindowApi.cpp` | oui | `mapPixelToCoords`/`mapCoordsToPixel` sur vue tournée et décalée ; couleur compactée reproduite à l'octet près ; mélange alpha ; débordement de lot à `maxQuads = 2` ; `close()` |
| `ShaderErrors.cpp` | oui | Un shader invalide est détecté et journalisé plutôt que d'être utilisé |

## Deux pièges rencontrés en les écrivant

- **Lire le framebuffer avant `display()`.** `display()` échange les tampons, après quoi
  le back buffer est indéfini : un `glReadPixels` qui suit renvoie du noir. Les tests
  forcent le vidage du lot avec `window.setView(window.getView())`, puis lisent, sans
  jamais appeler `display()`.
- **Coordonnées inversées.** L'origine de `glReadPixels` est en bas à gauche, celle de
  gl2d en haut à gauche : les tests convertissent avec `hauteur - y`.

## Sans écran

Les six tests marqués « écran » créent une `RenderWindow` et appellent directement des
fonctions GL. Sans serveur X, la création échoue — la bibliothèque se dégrade
correctement, chaque appel de dessin devenant inopérant — mais les appels GL bruts
passeraient par des pointeurs que glad n'a jamais pu charger. Ils s'arrêtent donc tôt
avec le code 77. Sous CI, `xvfb-run` permet de les exécuter réellement.
