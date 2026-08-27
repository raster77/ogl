# tests

Programmes de vérification écrits pendant l'application de [../code-review.md](../code-review.md)
et de [../code-review-before-commit.md](../code-review-before-commit.md).
Chacun est un exécutable autonome : il renvoie **0** s'il passe, **1** s'il échoue, et
**77** (convention CTest pour « ignoré ») si aucun contexte OpenGL n'est disponible.

Ils ne sont **pas encore câblés dans CMake**.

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
| `PostProcessIdentity.cpp` | oui | Écrits pendant [../post-processing.md](../post-processing.md). Chaîne à 0, 1 et 2 effets identité : un carré rouge dans le coin haut-gauche de la scène ressort au coin haut-gauche de la fenêtre. Attrape le sens des Y (section 3.1 de post-processing.md) et le blit final. |
| `PostProcessChainOrder.cpp` | oui | Deux effets non commutatifs (`keepRed` puis `swapRedBlue`, et l'inverse) : le résultat prouve l'ordre d'insertion et le sens du ping-pong. |
| `PostProcessSceneInput.cpp` | oui | Une passe de composition lisant `u_Scene` après deux passes qui font tourner les canaux : la texture de scène est intacte (non écrasée par le ping-pong) et l'unité de texture 1 a survécu au draw (section 3.5). |
| `PostProcessViewRestore.cpp` | oui | Une caméra posée avant `chain.clear()` est bien celle qui rend la scène (`chain.setView`), et `window.getView()` est identique après `chain.display()` ; un draw d'overlay après la chaîne atterrit au bon endroit et n'est pas effacé. |
| `PostProcessResize.cpp` | oui | `resize()` puis frame complète : pas d'erreur GL, blit rééchantillonné correctement, `resize()` vers la même taille est un no-op ; une caméra posée via `setView` survit à `resize()`, et une chaîne qui n'a jamais appelé `setView` reste calée sur la nouvelle taille (section 1.2). |
| `PostProcessScissor.cpp` | oui | Le même rectangle scissor est retourné en Y contre la hauteur propre de chaque cible successive (fenêtre, puis `RenderTexture` de hauteur différente, puis retour) ; `clear()` est bien découpé par le scissor (section 2.1) ; une largeur/hauteur négative est clampée plutôt que transmise à `glScissor` (section 1.3). |
| `PostProcessMidFrameMutation.cpp` | oui | `chain.addEffect()`/`chain.resize()` appelés entre `clear()` et `display()` (section 1.1) : la scène du frame en cours n'est pas perdue dans le framebuffer de la fenêtre. |

## Deux pièges rencontrés en les écrivant

- **Lire le framebuffer avant `display()`.** `display()` échange les tampons, après quoi
  le back buffer est indéfini : un `glReadPixels` qui suit renvoie du noir. Les tests
  forcent le vidage du lot avec `window.setView(window.getView())`, puis lisent, sans
  jamais appeler `display()`.
- **Coordonnées inversées.** L'origine de `glReadPixels` est en bas à gauche, celle de
  gl2d en haut à gauche : les tests convertissent avec `hauteur - 1 - y` (la rangée `hauteur - 1`
  est la dernière rangée valide ; `hauteur - y` seul est décalé d'un pixel).

## Sans écran

Les treize tests marqués « écran » créent une `RenderWindow` et appellent directement des
fonctions GL. Sans serveur X, la création échoue — la bibliothèque se dégrade
correctement, chaque appel de dessin devenant inopérant — mais les appels GL bruts
passeraient par des pointeurs que glad n'a jamais pu charger. Ils s'arrêtent donc tôt
avec le code 77. Sous CI, `xvfb-run` permet de les exécuter réellement.
