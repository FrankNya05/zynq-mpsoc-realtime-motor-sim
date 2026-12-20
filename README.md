# Simulation temps réel d'un moteur CC alimenté par un convertisseur abaisseur sur MPSoC Zynq UltraScale+

Simulation matérielle en temps réel (HIL) d'un entraînement à courant continu : un convertisseur abaisseur (buck)
alimente l'induit d'un moteur CC couplé à une charge mécanique par un arbre flexible. Les modèles sont répartis sur
les unités de calcul hétérogènes du MPSoC Zynq UltraScale+ (carte Avnet ZUBoard 1CG) selon leurs contraintes temporelles,
avec une communication synchrone et déterministe entre elles et une interface de supervision sur PC.

Projet réalisé dans le cadre du cours GEI-1093 *Conception des systèmes en temps réel pour les applications d'ingénierie*
à l'Université du Québec à Trois-Rivières (automne 2026).

## Architecture

| Unité de calcul | Rôle | Pas de calcul |
|---|---|---|
| FPGA (logique programmable) | Modèle d'état du convertisseur et de l'induit (interrupteurs résistifs, commutation naturelle de la diode) · génération MLI 20 kHz · base de temps commune | 200 ns |
| ARM Cortex-A53 (bare-metal) | Modèle mécanique à deux masses : rotor, arbre en torsion, charge | 10 µs |
| ARM Cortex-R5, cœur 0 | Commande en cascade : régulateur PI de vitesse et régulateur PI de courant | ≈ 10 µs (courant), multiple entier pour la vitesse |
| ARM Cortex-R5, cœur 1 (FreeRTOS + lwIP) | Acquisition dans un tampon circulaire et communication Ethernet avec le PC | — |
| PC (Python) | Affichage temps réel des courants et vitesses, réglage de la consigne de vitesse et du couple résistif | — |

```
 ω_L* ──► PI vitesse ──► i_a* ──► PI courant ──► d ──► MLI 20 kHz ──► S ──► Buck + induit ──► i_a ──► Mécanique ──► ω_L
           R5 (cœur 0)            R5 (cœur 0)            FPGA                  FPGA                    A53
```

Les deux cœurs Cortex-R5 fonctionnent en mode séparé (*split*) : l'un est dédié à la commande, l'autre à la communication.

## Organisation du dépôt

| Dossier | Contenu |
|---|---|
| `fpga/` | Sources HDL : modèle électrique, générateur MLI, base de temps, bancs d'essai, contraintes |
| `vivado/` | Scripts Tcl permettant de reconstruire le projet Vivado et le *block design* |
| `ps_a53_mecanique/` | Application bare-metal du Cortex-A53 (modèle mécanique) |
| `ps_r5_controle/` | Application du Cortex-R5 cœur 0 (asservissement) |
| `ps_r5_comm/` | Application FreeRTOS + lwIP du Cortex-R5 cœur 1 (tampon circulaire, Ethernet) |
| `gui_python/` | Interface graphique de supervision sur PC |
| `matlab/` | Génération des matrices discrètes, réglage des régulateurs, comparaison avec la simulation hors ligne |
| `docs/` | Interfaces entre modules, budget temporel, résultats de validation |

## Environnement

- AMD Vivado et Vitis 2022.2
- MATLAB / Simulink R2024b avec Simscape Electrical
- Python 3
- Carte Avnet ZUBoard 1CG (MPSoC Zynq UltraScale+ XCZU1CG-SBVA484-1-E)

## Contribuer

La marche à suivre (branches, revues, ce qui doit être versionné ou non) est décrite dans [`CONTRIBUTING.md`](CONTRIBUTING.md).
Les règles destinées aux assistants de programmation sont dans [`AGENTS.md`](AGENTS.md).
Les échanges entre modules sont documentés dans [`docs/interfaces.md`](docs/interfaces.md).

## Équipe

- Nya Yatat Frank Armand
- Ngomen Ulruch Marcial
- Dao Alliya Nadatt
- Agossou Fulbert
- Sylla Khady
