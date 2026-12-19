# fpga

Sources matérielles du système, exécutées dans la logique programmable du MPSoC.

- Modèle d'état du convertisseur abaisseur et de l'induit, pas de calcul de 200 ns
- Générateur MLI à 20 kHz
- Base de temps commune et signalisation des pas de calcul vers les processeurs

| Dossier | Contenu |
|---|---|
| `src/` | Sources VHDL / Verilog |
| `sim/` | Bancs d'essai |
| `constraints/` | Contraintes `.xdc` |

Le projet Vivado se reconstruit à partir des scripts du dossier [`vivado/`](../vivado).

Responsable : Ngomen Ulruch Marcial (point 1.1 de l'énoncé).

## Architecture

```
buck_axi                esclave AXI-Lite (8 registres) et interruptions, place dans le block design
 └─ buck_top            assemblage, aucune logique propre
     ├─ base_temps      top_200ns (20 coups), top_10us (50 pas), top_mli (250 pas), cpt_mli
     ├─ gen_mli         gw = 1 si cpt_mli < rapport ; rapport figé au top_mli ; limité à 250
     └─ buck_coeur      un pas du modèle d'état toutes les 200 ns
```

`buck_bd_wrap` (simple conversion de types, utilisée avec une VIO pour les essais du 2026-12-04) est remplacée par `buck_axi`
dans le *block design* ; elle reste disponible pour la mise au point.

Horloge : 100 MHz (`pl_clk0` du PS). Reset synchrone, actif à 0.

## Fichiers

| Fichier | Rôle |
|---|---|
| `src/buck_coeffs_pkg.vhd` | formats et coefficients des 4 jeux de matrices (généré par `sim/modele_bit_a_bit.py`) |
| `src/base_temps.vhd` | repères de temps 200 ns / 10 µs / 50 µs |
| `src/gen_mli.vhd` | commande de l'interrupteur S, MLI 20 kHz |
| `src/buck_coeur.vhd` | calcul d'un pas : test de la diode puis x[k+1] = A·x[k] + B·u[k] |
| `src/buck_top.vhd` | assemblage des trois blocs |
| `src/buck_axi.vhd` | esclave AXI-Lite : 8 registres (0x00 à 0x1C), `e` actif au `top_10us` suivant, `RAPPORT` saturé à 250, interruptions `irq_10us` et `irq_mli`, sorties `dbg_` pour l'ILA |
| `src/buck_bd_wrap.vhd` | ancienne enveloppe pour le block design (ports `std_logic_vector`), essais avec VIO |
| `sim/tb_base_temps.vhd`, `sim/tb_gen_mli.vhd` | bancs d'essai automatiques de la base de temps et de la MLI |
| `sim/tb_buck_coeur.vhd`, `sim/tb_buck_top.vhd` | bancs d'essai au bit près, comparés aux vecteurs du modèle Python |
| `sim/modele_bit_a_bit.py` | modèle de référence en entiers ; génère `buck_coeffs_pkg.vhd` et `vecteurs_buck.txt` |
| `sim/vecteurs_assemblage.py` | génère `vecteurs_top.txt` pour `tb_buck_top` |
| `sim/comparer_capture.py` | compare au bit près une capture ILA (CSV) de la carte au modèle Python |
| `sim/tb_buck_axi.vhd` | banc d'essai de `buck_axi` (VHDL-2008) : joue le processeur maître AXI, 9 tests automatiques |
| `sim/comparer_e5.py` | compare au bit près les valeurs lues par l'A53 (essai E5 de `test_axi.c`) au modèle Python |
| `test_carte/src/test_axi.c` | application A53 *standalone* de test de la liaison : registres, `NUM_PAS`, interruptions 121/122, durée d'une lecture AXI, captures de `IA`/`IL` |
| `constraints/buck_coeur_ooc.xdc` | horloge de 10 ns pour la synthèse du cœur seul (hors contexte) |

## Interface avec les processeurs

Registres, adresse (`0x8000_0000`), interruptions 121/122 et règles d'utilisation : voir [`docs/interfaces.md`](../docs/interfaces.md).

## Interface de `buck_bd_wrap` / `buck_top`

| Port | Sens | Format | Signification |
|---|---|---|---|
| `clk`, `resetn` | entrée | 1 bit | 100 MHz ; reset synchrone actif à 0 |
| `rapport_in` | entrée | 8 bits non signé, 0 à 250 | rapport cyclique demandé (125 = 50 %) ; pris en compte au `top_mli` |
| `e` | entrée | 48 bits signé, 32 après la virgule | f.c.é.m. du moteur [V] |
| `x_il_neg` | sortie | 48 bits signé, 32 après la virgule | **−iL** [A] (convention de signe Simscape) |
| `x_vc` | sortie | idem | vC [V] |
| `x_ia` | sortie | idem | ia [A] |
| `sw_diode` | sortie | 1 bit | 1 = diode passante |
| `gw` | sortie | 1 bit | 1 = interrupteur S fermé |
| `rapport` | sortie | 8 bits | rapport cyclique appliqué pendant la période en cours |
| `pret` | sortie | impulsion | nouvel état disponible, 13 coups (130 ns) après `top_200ns` |
| `top_200ns`, `top_10us`, `top_mli` | sortie | impulsions | début d'un pas, d'un pas de 10 µs, d'une période MLI (alignés) |

Valeur réelle d'un état = entier sur 48 bits / 2^32. Exemple : 100 V = `x"006400000000"`.
Les coefficients sont sur 44 bits dont 32 après la virgule. 16 bits avant la virgule sont nécessaires :
avec un rapport de 50 % et e = 0 V (moteur bloqué), ia atteint environ 4 960 A sur la carte.

## Simuler

Ordre de compilation : `buck_coeffs_pkg`, `base_temps`, `gen_mli`, `buck_coeur`, `buck_top`, puis le banc d'essai.
Testé avec GHDL et le simulateur de Vivado 2022.2.

Les bancs `tb_buck_coeur` et `tb_buck_top` lisent un fichier de vecteurs indiqué par le générique `FICHIER`
(valeur par défaut : chemin absolu de la machine d'origine). Le passer à la simulation, par exemple :

```bash
python fpga/sim/modele_bit_a_bit.py      # écrit vecteurs_buck.txt (et buck_coeffs_pkg.vhd) à côté du script
python fpga/sim/vecteurs_assemblage.py   # écrit vecteurs_top.txt
ghdl -r tb_buck_coeur -gFICHIER=fpga/sim/vecteurs_buck.txt
```

`tb_buck_axi` (VHDL-2008, environ 1 min, aucun fichier de vecteurs) :

```bash
cd fpga
ghdl -a --std=08 src/buck_coeffs_pkg.vhd src/base_temps.vhd src/gen_mli.vhd src/buck_coeur.vhd src/buck_top.vhd src/buck_axi.vhd sim/tb_buck_axi.vhd
ghdl -e --std=08 tb_buck_axi && ghdl -r --std=08 tb_buck_axi    # attendu : BILAN tb_buck_axi : 0 erreur
```

Les fichiers de vecteurs ne sont pas versionnés (2,5 Mo et 0,9 Mo, régénérables).
`modele_bit_a_bit.py` lit `BUCK.mat` (matrices discrétisées à 200 ns par `Matrix_GEN.m`, `c2d` méthode tustin).
Le chemin de `BUCK_MAT` en tête du script est celui de la machine d'origine : l'adapter ; les `.mat` ne sont pas versionnés.
Si le script régénère `buck_coeffs_pkg.vhd`, il l'écrit dans `sim/` : le copier dans `src/` seulement si les matrices ont changé.

## Résultats

| Vérification | Résultat |
|---|---|
| `tb_base_temps`, `tb_gen_mli` (GHDL et Vivado) | 0 erreur |
| `tb_buck_coeur` : 12 500 pas comparés au modèle en entiers | identique au bit près |
| `tb_buck_top` : 4 249 pas | identique au bit près |
| Synthèse du cœur seul, 100 MHz | WNS +5,861 ns ; 87 DSP / 216 |
| Système complet sur ZUBoard (PS + reset + modèle + VIO + ILA) | WNS +4,296 ns ; WHS +0,010 ns ; 87 DSP ; 0 avertissement critique |
| Temps de calcul mesuré sur carte (ILA) | 13 coups = 130 ns sur 200 ns |
| Échelon de rapport 0 → 125, e = 0 V, capture ILA de 4 094 pas comparée par `comparer_capture.py` | identique au bit près |
| `tb_buck_axi` (GHDL 4.1) : protocole AXI, figeage au `top_10us`, `e` au `top_10us` suivant, `RAPPORT` au `top_mli`, saturation, signe | 9 tests, 0 erreur ; défaut volontaire détecté |
| Système complet avec AXI (PS + HPM0 LPD + interconnect + `buck_axi` + Concat + ILA), 2026-12-19 | WNS +4,122 ns ; WHS +0,019 ns ; 87 DSP ; 4 569 LUT ; 0 avertissement critique |
| `test_axi.c` sur la carte (A53, 2026-12-19) | 6 essais, 0 échec : 100 000 interruptions 121 et 20 000 interruptions 122 en 1 s sans perte ; lecture AXI 280 ns |
| Essai E5 : `IA` et `IL` lus par l'A53 à 1, 2, 5, 10, 40, 80 pas après `RAPPORT` = 125, comparés par `comparer_e5.py` | 6/6 identiques au bit près |

## Points ouverts

- Les interruptions sont déclarées au niveau haut dans le `.xsa` : chaque application doit les passer en front montant (voir `docs/interfaces.md`).
- Effet d'un `e` non nul sur le modèle vérifié en simulation (`tb_buck_axi`, T5) ; pas encore mesuré sur la carte.
- Le modèle de diode reproduit celui de l'enseignant (seuil 0,1 V) : il laisse passer un courant inverse jusqu'à environ −100 A.
