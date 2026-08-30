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

### Sous Windows / MSYS2

Mêmes commandes, avec `-lopengl32 -lgdi32 -luser32 -lshell32` à la place des bibliothèques X11/GL,
et **`C:\msys64\ucrt64\bin` en tête du `PATH`** :

```bash
export PATH="/c/msys64/ucrt64/bin:$PATH"
```

Sans ça, les exécutables partent en *segmentation fault* au lancement — typiquement les quatre qui
chargent un asset (`AlphaTexture`, `SdfAtlasFiltering`, `SdfTextRendering`, `ShaderBatching`), les
autres passant malgré tout, ce qui rend le diagnostic trompeur. La cause n'est pas dans le code :
Git for Windows place son propre `C:\Program Files\Git\mingw64\bin` avant `ucrt64` dans le `PATH`
d'un shell Git Bash, et y livre ses versions de `libstdc++-6.dll`, `libgcc_s_seh-1.dll` et
`libwinpthread-1.dll`, compilées par un GCC plus ancien contre **msvcrt**. Le projet, lui, est
compilé par le GCC d'`ucrt64` contre **UCRT** (voir `CMAKE_CXX_COMPILER` dans `build/CMakeCache.txt`).
Les exécutables chargent donc un runtime C++ qui n'est pas le leur. Remettre `ucrt64` en tête suffit.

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
| `SdfTextRendering.cpp` | oui | Écrit pendant [../new-features.md](../new-features.md), "Texte SDF". Couvre deux choses : (1) le rejet de `assets/Fluctuation.otf`, une police à contours CFF ("OTTO") que ce `stb_truetype` vendorisé bake en blocs corrompus via `stbtt_GetGlyphSDF` (vérifié en comparant avec une vraie police TrueType) alors que `Font`/`stbtt_BakeFontBitmap` rasterise le même fichier sans problème (chemin de code différent) -- `SdfFont::isValid()` à `false`, `getGlyph`/`getTexture`/`getShader` sûrs sur une police rejetée (pas d'accès hors bornes -- régression sur un bug latent partagé avec `Font::getGlyph`, présent aussi avant ce correctif) ; (2) le rendu réel avec `assets/Roboto-Regular.ttf` (TrueType) : le shelf-packer place deux glyphes de largeurs très différentes (`I`/`W`) dans des rects d'atlas distincts et non chevauchants, `'é'` (Latin-1 Supplement) est bien baké et `'Ā'` (juste après, U+0100) retourne `nullptr`, `getLocalBounds()` correspond à l'avance/hauteur de ligne mises à l'échelle, et un `SdfText` "H" rendu sans puis avec un contour (`setOutlineColor`/`setOutlineThickness`) montre le remplissage inchangé, l'anneau de contour qui apparaît exactement là où il est absent sans contour, et le fond qui reste intact dans les deux cas. |
| `ShaderBatching.cpp` | oui | Écrit pendant l'application de la section 2.1 de [../code-review.md](../code-review.md). Le batching des quads à shader personnalisé : le report dans le lot est observé *depuis l'intérieur* du drawable, qui lit le framebuffer entre ses deux quads et n'y trouve pas encore le premier ; le lot est bien vidé quand `draw` rend la main ; un `drawQuad` appelé directement, hors de tout `draw` (le cas de `ShaderEffect`), reste immédiat ; les trois coupures de lot — second shader, seconde texture, second `BlendMode` — se produisent bien à l'intérieur d'un même `draw` ; et deux `draw` partageant un shader gardent chacun ses uniformes, avec deux `RectangleShape` teintés puis deux `SdfText` à contours de couleurs différentes. |
| `Culling.cpp` | oui | Écrit pendant [../new-features.md](../new-features.md) (item "Culling"). Un quad/cercle loin hors-vue ne perturbe pas le lot autour de lui ; un quad à cheval sur le bord de la vue reste dessiné (test AABB conservateur) ; faire défiler la vue rend visible un quad précédemment hors-vue ; une vue tournée ne rejette pas à tort une forme proche de son centre ; une vue dégénérée (taille nulle) ne rejette rien, comme le repli identité de `View::getViewProjectionMatrix` ; un quad **et** un cercle hors-vue qu'un vertex shader personnalisé ramène à l'écran restent dessinés, le culling étant sauté dès qu'un shader valide est fourni. Couvre aussi `drawPrimitives` : un `ConvexShape`/`PrimitiveArray` hors-vue est rejeté sans perturber les quads voisins ; un primitif visible reste à sa place dans l'ordre de soumission, malgré le `flushQuadBatch` déplacé après la construction de ses sommets ; les bornes cachées d'un `ConvexShape` englobent son contour et pas seulement son remplissage. |
| `TranslatedBy.cpp` | non | Écrit pendant l'application de la section 2.2 de [../code-review.md](../code-review.md). `Mat4::translatedBy` rend **la même matrice** que le produit général `transform * Mat4::translate(...)` qu'il remplace dans les deux boucles de glyphes — 2 400 cas couvrant rotation, échelle négative et miroir — et reste `constexpr` (deux `static_assert`). |
| `AlphaTexture.cpp` | oui | Écrit pendant l'application de la section 2.3 de [../code-review.md](../code-review.md). `Texture2D::Format::Alpha` échantillonne exactement comme l'expansion RGBA blanc opaque qu'il remplace : deux sprites teintés lus pixel à pixel sur quatre paliers de couverture, plus le mélange attendu sur le fond. Les atlas de `Font` et `SdfFont` sont bien en `Format::Alpha`, et un texte blanc sur fond bleu est balayé sur toute sa boîte englobante : de l'encre blanche **et** du fond intact entre les glyphes, aucun pixel rouge pur — c'est exactement ce que produirait un `GL_RED` non swizzlé (`(r, 0, 0, 1)`, donc alpha 1 partout). Vérifié comme discriminant en désactivant temporairement le swizzle : 7 vérifications passent en échec. |
| `StaleEffectInput.cpp` | oui | Écrit pendant l'application du point 1.5 de [../code-review.md](../code-review.md). Une entrée de `ShaderEffect` devenue invalide entre deux frames : son uniforme est ramené sur l'unité 0 (la source de la passe) au lieu de rester sur l'unité que la frame précédente lui avait donnée et qu'une *autre* entrée occupe désormais. Le shader échantillonne `u_A`, `u_B` et `u_Texture` (branche jamais prise, pour que rien ne soit optimisé), la scène est bleue et les deux entrées rouge/verte : sans le correctif la lecture renvoie le vert de `u_B`, vérifié en désactivant temporairement le `setInt`. |
| `UniformDiagnostic.cpp` | oui | Écrit pendant l'application du point 1.7 de [../code-review.md](../code-review.md). `Shader::hasUniform` sonde sans rien journaliser, et **sans** consommer le « uniform not found » qu'un `setXxx` ultérieur sur le même nom doit encore émettre ; ce diagnostic reste émis une seule fois, sondé ou non. `std::cerr` est capturé par redirection de `rdbuf` et les occurrences comptées. Vérifié comme discriminant en remettant le drapeau `missReported` à `true` dans `hasUniform` (l'ancien comportement) : la vérification correspondante tombe en échec. |
| `SdfAtlasFiltering.cpp` | oui | Écrit pendant l'application du point `SdfFont.cpp:208` de la section 4 de [../code-review.md](../code-review.md) — la réévaluation que ce point demandait une fois 1.1 corrigé. L'atlas de `SdfFont` n'est **plus** mipmappé : mipmapper un champ de distance *clampé* moyenne l'intérieur d'un jambage avec les valeurs saturées « loin dehors » et le fait passer sous le seuil du shader, donc il s'érode au lieu de s'adoucir. Mesuré sur `"Handgloves 123 mixed Case"` en blanc sur noir à 14 px : mipmappé, la couverture tombe **28 % en dessous** de `Text` et **aucun** pixel n'atteint l'opacité pleine ; sans mips elle est 12 % au-dessus, le léger épaississement attendu d'un champ de distance seuillé à 0,5. L'argument habituel *pour* le mipmapping — la stabilité en mouvement — va dans le même sens : sur un balayage sous-pixel d'un pixel à 12 px, la couverture oscille de 22 % crête à crête avec les mips contre 3,6 % sans. Le test remet le mipmapping en marche à la fin pour vérifier que chacune de ses vérifications discrimine bien. |
| `BlurEffectSoftening.cpp` | oui | Écrit pendant l'application de [../post-processing.md](../post-processing.md), section 5 "Étapes suivantes". Un carré clair à bord dur sur fond sombre, passé dans une `PostProcessChain` avec un seul `BlurEffect` : le bord gauche (une ligne verticale, adoucie seulement par la passe horizontale) *et* le bord haut (une ligne horizontale, adoucie seulement par la passe verticale) ressortent tous les deux en dégradé, ni la couleur claire ni la couleur sombre pures — un bug qui sauterait la passe verticale (écrire directement dans `destination` au lieu de la cible intermédiaire) laisserait le bord haut intact tout en passant quand même la vérification du bord gauche seule. Le centre du carré reste clair, le fond loin du bord reste sombre. |
| `BloomEffectGlow.cpp` | oui | Écrit pendant l'application de [../post-processing.md](../post-processing.md), section 5. Un carré lumineux (mais pas saturé, pour laisser de la marge au composite additif) sur fond sombre sous le seuil, passé dans une chaîne avec un seul `BloomEffect` : un point juste à l'extérieur du carré devient nettement plus clair (le glow bave dessus), un point loin du carré reste inchangé (le bright-pass a bien filtré le fond sombre), et le carré lui-même ressort au moins aussi lumineux qu'avant (composite additif, jamais de perte). |
| `BloomEffectSceneless.cpp` | oui | Écrit pendant la revue de code de `BlurEffect`/`BloomEffect`. `BloomEffect::run` appelé sans scène : le composite doit écrire le glow seul. Deux bugs distincts atterrissent ici, tous deux exclus par la même vérification. Un `u_Scene` laissé non initialisé lit l'unité de texture 0, qui contient le glow de la passe elle-même — le composite devient `glow + glow · intensité` au lieu de `glow · intensité`. Un `u_Scene` laissé sur l'unité que l'appel précédent lui avait donnée échantillonne ce qui occupe encore l'unité 1 (ici la scène), le même piège que `StaleEffectInput.cpp` couvre pour `ShaderEffect` : le test appelle donc `run` **avec** une scène d'abord, puis sans. Champs uniformes plutôt que formes (le flou d'un champ uniforme borné à ses bords est le même champ uniforme), et `setIntensity(0.5)` plutôt que le 1,6 par défaut pour qu'aucune valeur mesurée ne sature à 255 — à 1,6 la version correcte et la version buguée clippent toutes les deux et la vérification ne prouve rien. Vérifié comme discriminant en retirant la branche `else` : la seconde ligne tombe en échec (85 au lieu de 25 sur le bleu). |
| `PostProcessEffectPassthrough.cpp` | oui | Écrit pendant la revue de code de `BlurEffect`/`BloomEffect`. Un effet doit écrire sa destination **même quand il découvre qu'il ne peut pas tourner** : la chaîne s'est déjà engagée sur lui dès que `isValid()` a dit oui et lit la destination juste après `apply`, donc un `return` sec y laisse le contenu du ping-pong du frame précédent et le propage au reste de la chaîne (et fait sauter l'assertion de `RenderWindow::display(target)` en debug). Le déclencheur atteignable depuis un test est une source inutilisable — un échec d'allocation d'une cible intermédiaire prend la branche identique mais ne se provoque pas à la demande. `BlurEffect::run` et `BloomEffect::run` doivent tous deux retomber sur `PostProcessEffect::blitPassthrough`, qui sans source utilisable écrit la texture blanche du moteur, le repli de tous les autres chemins de dessin : le vert pré-rempli dans la destination doit avoir disparu. Une troisième vérification passe une vraie source pour que les deux premières ne passent pas simplement parce que tout écrit du blanc. Vérifié comme discriminant en remettant le `return` sec dans chaque effet à tour de rôle. |
| `AnimatedSpriteAdvance.cpp` | oui (contexte seulement) | Écrit pendant l'application du point `AnimatedSprite.cpp:119` de la section 4 de [../code-review.md](../code-review.md). L'avance de frame bornée (une division au lieu d'une boucle frame par frame) est comparée **différentiellement** à un oracle qui exécute la boucle d'origine telle quelle : 4 000 séquences aléatoires × 12 mises à jour, mélangeant des deltas ordinaires et des blocages de plusieurs secondes, soit 18 400 transitions de frame et 1 986 fins d'animation, zéro divergence sur la frame comme sur `isPlaying`. C'est ce test qui a attrapé la seule vraie différence de la réécriture : atterrir **exactement** sur la dernière frame d'une séquence non bouclée ne termine pas l'animation (cette frame doit encore être affichée pendant son propre `frameTime`), seul le fait de la dépasser le fait. Vérifie aussi le bornage lui-même : une heure de temps écoulé contre un `frameTime` de 1 µs — 3,6 milliards d'itérations sous l'ancienne boucle — passe en une fraction de milliseconde et atterrit sur la bonne frame. |
| `TweenInterpolation.cpp` | non | Écrit à l'ajout de `Tween`/`Easing`. `Tween<float>`/`Tween<Vec2>` interpolent linéairement au bon ratio ; `QuadIn`/`QuadOut` s'écartent du linéaire dans le bon sens à `t = 0.5` mais atterrissent tous les deux exactement sur la valeur de fin (et arrêtent `isPlaying`) une fois la durée écoulée ; un tween non bouclé fige sur sa valeur de fin même si `update` est rappelé ensuite ; un tween bouclé s'enroule (calculé directement, pas pas à pas, même idée que `AnimatedSprite::update`) et continue de jouer ; `play`/`pause`/`stop` reproduisent la sémantique d'`AnimatedSprite` (`stop` remet à la valeur de départ) ; `lerp(Color, Color, t)` interpole canal par canal et clampe `t` hors de [0, 1] — vérifié à `t = -1` et `t = 2`, qui doivent rendre exactement la couleur de départ et celle de fin : sans le clamp, la surcouche d'extrapolation passerait une valeur négative ou > 255 à `static_cast<uint8_t>`, ce qui est un comportement indéfini. Vérifié comme discriminant en remplaçant le clamp par `float clamped = t;` : les deux vérifications tombent en échec. Enfin, une durée non positive **termine** le tween au premier `update` (valeur de fin, `isPlaying()` faux) au lieu de le figer sur sa valeur de départ — y compris en bouclage, un tour de longueur nulle n'ayant rien à répéter — mais reste sans effet en pause ; le cas est atteignable sans le vouloir puisque `Time::seconds` tronque aux microsecondes entières, ce que le test vérifie aussi. Vérifié comme discriminant en remettant l'ancien `if (!playing || duration <= Time::Zero) return;`. |

## Deux pièges rencontrés en les écrivant

- **Lire le framebuffer avant `display()`.** `display()` échange les tampons, après quoi
  le back buffer est indéfini : un `glReadPixels` qui suit renvoie du noir. Les tests
  forcent le vidage du lot avec `window.setView(window.getView())`, puis lisent, sans
  jamais appeler `display()`.
- **Coordonnées inversées.** L'origine de `glReadPixels` est en bas à gauche, celle de
  gl2d en haut à gauche : les tests convertissent avec `hauteur - 1 - y` (la rangée `hauteur - 1`
  est la dernière rangée valide ; `hauteur - y` seul est décalé d'un pixel).

## Sans écran

Les dix-sept tests marqués « écran » créent une `RenderWindow` et appellent directement des
fonctions GL. Sans serveur X, la création échoue — la bibliothèque se dégrade
correctement, chaque appel de dessin devenant inopérant — mais les appels GL bruts
passeraient par des pointeurs que glad n'a jamais pu charger. Ils s'arrêtent donc tôt
avec le code 77. Sous CI, `xvfb-run` permet de les exécuter réellement.
