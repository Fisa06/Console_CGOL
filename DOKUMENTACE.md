# Conwayova hra života v konzoli

Autor: Fisa06

## 1. Popis programu

V projektu je vytvořená Conwayova hra života jako konzolová aplikace pro Windows. Program vykresluje velkou dvourozměrnou mapu pomocí ASCII znaků, umožňuje pohyb kamery po mapě, editaci buněk před spuštěním simulace, výběr předpřipravených vzorů a následné spuštění pravidel Conwayovy hry života.

Kromě samotné simulace se v projektu řeší i několik dalších věcí. Patří sem větší dynamicky alokovaný svět, přizpůsobení mapy podle konzolového okna, jednoduché textové rozhraní a rozdělení programu do vlastních modulů.

Mapa je uložená jako jednorozměrné pole znaků. Živé buňky jsou reprezentované znakem `#`, mrtvé buňky mezerou a pevný okraj mapy znakem `@`, ale tyto znaky i další nastavení lze upravit v souboru `app_config.h`. Okraj se nepočítá jako živá buňka, aby neovlivňoval Conwayovu simulaci.

## 2. Ovládání

### Hlavní menu

- `W/S` nebo šipky: pohyb v menu.
- `Enter`: potvrzení vybrané položky.
- `Start Game`: otevření editoru s ukázkovou mapou.
- `Random Map Gen`: otevření editoru s náhodně vygenerovanou mapou.
- `Maps`: výběr předpřipravených map a vzorů.
- `Help`: zobrazení nápovědy.
- `Exit`: ukončení programu.

### Editor mapy

- `W/A/S/D`: pohyb blikajícího editorového kurzoru.
- `Šipky`: pohyb kamery po mapě.
- `Ctrl + šipky`: rychlý pohyb kamery.
- `Space`: položení aktuálně vybraného nástroje nebo přepnutí jedné buňky.
- `0`: základní kurzor pro přepínání jedné buňky.
- `1-9`, numpad nebo česká horní řada: výběr základní Conwayovy struktury.
- `C`: vyčištění vnitřku mapy.
- `R`: návrat na uložený startovní stav aktuální mapy.
- `N`: nová náhodná mapa.
- `F`: zmenšení světa na aktuální cílovou velikost podle okna.
- `H`: zapnutí nebo vypnutí HUD panelu.
- `M`: zapnutí nebo vypnutí minimapy.
- `Ctrl + Plus/Minus` nebo numpad `+/-`: změna velikosti konzolového fontu.
- `Enter`: uložení aktuálně editované mapy a spuštění simulace.
- `Esc`: návrat do hlavního menu.

### Běžící simulace

- Šipky: pohyb kamery.
- `Ctrl + šipky`: rychlý pohyb kamery.
- `Q/E`: zrychlení nebo zpomalení simulace.
- `P`: pauza nebo pokračování simulace.
- `R`: reset na stav uložený při startu aktuální simulace.
- `N`: nová náhodná mapa.
- `F`: zmenšení světa na aktuální cílovou velikost podle okna.
- `H`: zapnutí nebo vypnutí HUD panelu.
- `M`: zapnutí nebo vypnutí minimapy.
- `Esc`: pauza a návrat do editoru.

## 3. Řešení problému

Program pracuje ve třech hlavních režimech: menu, editor a běžící simulace. Hlavní smyčka v `main.c` neustále čte velikost konzole, stav kláves a aktuální čas. Podle aktivního stavu volá příslušnou obsluhu menu, editoru nebo simulace.

Vykreslování probíhá přes znakový frame buffer. Nejprve se v paměti připraví kompletní obrazovka jako pole znaků a až potom se najednou zapíše do konzole pomocí Windows API. Díky tomu se omezuje blikání a není potřeba vypisovat každý znak samostatně přes `printf`.

Svět je v paměti větší než viditelná část konzole. Kamera určuje, která část světa se právě překreslí do okna. Při změně velikosti okna se svět podle potřeby zvětší a původní obsah se posune tak, aby zůstal přibližně ve středu. Nově vzniklé části mapy se vyplní mrtvými buňkami.

Při zmenšování světa klávesou `F` se nejprve vytvoří nové kopie aktuální i uložené mapy. Teprve když se obě kopie podaří alokovat, program zahodí staré buffery a přepne se na nové. Tím se předchází stavu, kdy by se zmenšila jen jedna mapa a druhá zůstala ve staré velikosti.

### Datový tok programu

Zjednodušený tok jednoho průchodu hlavní smyčkou vypadá takto:

1. Program přečte aktuální velikost konzole a případně aktuální velikost fontu.
2. Z velikosti okna a zoomu spočítá, kolik buněk světa má být logicky vidět.
3. Pokud je potřeba, zvětší svět a uloženou startovní mapu.
4. Podle aktuálního stavu aplikace obslouží menu, editor nebo běžící simulaci.
5. Vykreslovací funkce připraví frame buffer v paměti.
6. Hotový frame buffer se najednou zapíše do konzole.
7. Smyčka krátce usne, aby program zbytečně nezatěžoval procesor.

Toto rozdělení pomáhá udržet kód přehlednější. Vstup, simulace a vykreslování nejsou smíchané dohromady. Když se mění například pohyb kamery, není nutné zasahovat do Conwayových pravidel. Když se mění HUD nebo minimapa, není nutné měnit strukturu světa.

## 4. Conwayova pravidla

Simulace používá klasická pravidla Conwayovy hry života:

- Živá buňka s méně než dvěma živými sousedy umírá.
- Živá buňka se dvěma nebo třemi živými sousedy přežívá.
- Živá buňka s více než třemi živými sousedy umírá.
- Mrtvá buňka přesně se třemi živými sousedy ožije.

Každá generace se počítá do nového pomocného pole. Program tedy nepřepisuje buňky přímo v aktuální generaci, protože by tím ovlivnil výpočet sousedů u dalších buněk.

## 5. Struktura zdrojových souborů

- `main.c`: hlavní programová smyčka, přepínání obrazovek, inicializace světa a reakce na vysoké úrovni.
- `app_config.h`: makra pro nastavitelné hodnoty, například rychlosti, velikost světa, znaky buněk, HUD a minimapu.
- `app_types.h`: sdílené datové typy jako `World`, `Camera`, `Simulation`, `EditCursor` a stav aplikace.
- `world.c` / `world.h`: alokace, kopírování, zvětšování a zmenšování mapy, práce s buňkami a předpřipravené vzory.
- `simulation.c` / `simulation.h`: Conwayova pravidla, rychlost simulace, reset mapy, náhodná mapa, pauza a editorové akce.
- `console_controls.c` / `console_controls.h`: práce s Windows konzolí, velikost okna, zoom fontu, kamera a editorový kurzor.
- `render.c` / `render.h`: příprava frame bufferu, vykreslení mapy, menu, HUD panelu, minimapy a animovaného okraje.
- `tests/test_world.c`: jednoduchý automatický test pro bezpečné zmenšování světa.

## 6. Důležité funkce

### Správa světa

`create_world()` vytvoří hlavní datovou strukturu mapy. Podle zadané šířky a výšky alokuje pole `width * height` znaků, vyplní ho mrtvými buňkami a zavolá `apply_world_border()`, aby byl kolem celé mapy viditelný okraj. Funkce vrací úspěch nebo neúspěch, protože alokace paměti může selhat.

`free_world()` je bezpečný opak alokace. Uvolní buffer `cells`, nastaví ukazatel na `NULL` a rozměry na nulu. Díky tomu je jasné, že daná struktura už nevlastní žádnou paměť, a nehrozí náhodné opakované uvolnění stejného ukazatele.

`apply_world_border()` přepíše krajní řádky a sloupce mapy znakem `@`. Tato funkce se volá po vyčištění, resize, shrinku i po výpočtu generace. Okraj je jen vizuální pomůcka a Conwayova pravidla ho přeskakují.

`copy_world_interior()` kopíruje jen vnitřní část mapy, tedy oblast bez okraje. To je důležité při resetu a ukládání startovního stavu, protože okraj se vždy znovu vytváří samostatně. Funkce nejdříve cílovou mapu vyčistí, potom zkopíruje překrývající se část vnitřku a nakonec obnoví border.

`ensure_world_capacity_with_offset()` řeší zvětšení světa při větším okně nebo zoomu. Vypočítá cílovou velikost podle `WORLD_SCALE_FACTOR`, alokuje nový buffer, doprostřed zkopíruje starý obsah a zbytek vyplní mrtvými buňkami. Přes `offset_x` a `offset_y` vrací, o kolik se starý obsah posunul, aby kamera a kurzor mohly zůstat na stejném místě mapy.

`create_shrunk_world_copy()` dělá opačnou operaci pro klávesu `F`. Nevymění rovnou původní mapu, ale vytvoří novou zmenšenou kopii kolem aktuálního středu kamery. To umožňuje bezpečně připravit live mapu i uloženou startovní mapu a teprve potom je přepnout.

### Editace a předpřipravené mapy

`stamp_pattern()` vkládá ASCII strukturu do mapy. Znak `#` znamená živou buňku, ostatní znaky slouží jako mezery tvaru a nic nepřepisují. Díky tomu lze patterny vkládat i na existující mapu.

`stamp_edit_pattern()` je vyšší vrstva nad `stamp_pattern()`. Pokud je vybraný pattern `0`, přepne jednu buňku jako klasický kurzor. Pokud je vybraný pattern `1-9`, vloží odpovídající strukturu, například block, blinker nebo glider.

`seed_map()` je společný vstup pro menu. Menu nemusí znát jednotlivé seedovací funkce, pouze předá hodnotu `MapSeedType`. Funkce pak podle `switch` zavolá demo mapu, random mapu nebo konkrétní Life Lexicon pattern.

### Simulace

`count_live_neighbors()` projde okolí 3x3 kolem jedné buňky a spočítá pouze sousedy se znakem `#`. Protože okraj mapy má znak `@`, nepočítá se jako živá buňka a nedeformuje výsledek na krajích.

`step_simulation()` vypočítá jednu generaci. Nezapisuje výsledek rovnou do staré mapy, protože by tím ovlivnila ještě nevypočítané buňky. Místo toho vytvoří nové pomocné pole, do něj uloží výsledek podle Conwayových pravidel, staré pole uvolní a svět začne ukazovat na novou generaci.

`try_step_simulation()` hlídá časování simulace. Porovná aktuální čas s `last_step_at` a `step_delay_ms`. Pokud ještě neuplynula nastavená prodleva, nic nepočítá. Pokud prodleva uběhla, zavolá `step_simulation()`.

`update_speed_from_input()` obsluhuje klávesy `Q` a `E`. Mění prodlevu mezi generacemi, ale drží ji v mezích `MIN_SIMULATION_DELAY_MS` a `MAX_SIMULATION_DELAY_MS`, aby simulace nebyla ani příliš rychlá, ani zbytečně pomalá.

### Ovládání a stav aplikace

`update_camera_from_input()` pohybuje kamerou po mapě pomocí šipek. Kamera neurčuje samotný obsah mapy, pouze to, jakou část mapy vidíme. Při držení Ctrl se použije rychlejší krok `FAST_CAMERA_STEP`.

`update_edit_cursor_from_input()` pohybuje editorovým kurzorem pomocí `W/A/S/D`. Po každém pohybu se kurzor ohraničí pomocí `clamp_edit_cursor()`, aby zůstal uvnitř mapy a nepřepisoval border.

`run_main_menu()`, `run_pregen_menu()`, `run_edit_mode()` a `run_running_mode()` jsou hlavní stavové funkce v `main.c`. Každá z nich představuje jednu obrazovku programu. Obslouží vstup, případně změní `AppState` a zavolá renderovací funkci pro svoji obrazovku.

### Vykreslování

`render_world_frame()` převede část světa viditelnou kamerou do frame bufferu. Bere v úvahu `render_scale`, takže při zoomu může jedna logická buňka zabírat více konzolových znaků. V editoru navíc překreslí blikající kurzor.

`build_edit_frame()`, `build_running_frame()` a `build_menu_frame()` připraví kompletní obrazovku do existujícího bufferu. Tyto funkce ještě nic neposílají do konzole, jen skládají obsah v paměti.

`present_frame()` je poslední krok vykreslování. Posune konzolový kurzor na začátek okna a zapíše celé pole znaků naráz pomocí Windows API. Tato metoda je plynulejší než vypisování jednotlivých znaků přes `printf`.

`draw_action_message_overlay()`, `draw_minimap_overlay()` a HUD panelové funkce kreslí překryvné prvky nad mapou. Nejdříve vyplní obdélník mezerami, aby za panelem neprosvítaly buňky mapy, a potom dokreslí text a rámeček.

## 7. Dynamická alokace paměti

Projekt využívá dynamickou alokaci hlavně pro mapu světa a pro pomocné buffery. Struktura `World` obsahuje ukazatel `cells`, který ukazuje na alokované pole o velikosti `width * height`. Při výpočtu další generace se vytváří nové pole `next_cells`, do kterého se uloží výsledek. Po dokončení výpočtu se staré pole uvolní a mapa začne ukazovat na nové pole.

Dynamicky se alokuje také buffer pro animaci okraje a dočasné kopie mapy při zmenšování světa. Všechny tyto buffery se při ukončení programu uvolňují, aby nevznikaly zbytečné úniky paměti.

## 8. Sestavení a testování

Projekt se sestavuje pomocí CMake. V CLionu stačí otevřít projekt a spustit target `Console_CGOL`. Pro ruční build lze použít:

```powershell
cmake --build cmake-build-debug
```

Součástí projektu je i jednoduchý testovací target `Console_CGOL_tests`, který ověřuje kopírování a zmenšování světa:

```powershell
cmake --build cmake-build-debug
.\cmake-build-debug\Console_CGOL_tests.exe
```

## 9. Použité zdroje

Předpřipravené vzory jako pulsar, pentadecathlon, acorn, R-pentomino a Gosper glider gun vycházejí z webu `playgameoflife.com/lexicon`, který publikuje Life Lexicon Stephena A. Silvera pod licencí CC BY-SA 3.0.
