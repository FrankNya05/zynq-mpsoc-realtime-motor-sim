# ps_r5_comm

Application FreeRTOS + lwIP du Cortex-R5 cœur 1 (mode séparé).

- Acquisition des courants et vitesses dans un tampon circulaire
- Transmission décimée vers le PC par Ethernet
- Réception des consignes (vitesse, couple résistif) et redistribution aux autres unités

Responsable : Sylla Khady (section 2 de l'énoncé : communication).

Les formats, adresses et ports utilisés ici sont définis dans [`docs/interfaces.md`](../docs/interfaces.md).

| Dossier | Contenu |
|---|---|
| `src/` | Sources de l'application Vitis (à venir) |
| `sim/` | Outils Python pour tester la communication sans la carte |

## Tester la communication sans la carte

`sim/simulateur_carte.py` imite le R5 cœur 1 : il envoie des trames de données fictives au format réel
(UDP, port 5005, 16 octets, 1 000 trames/s) et reçoit les consignes (UDP, port 5006).
L'interface Python peut ainsi être développée avant que la carte soit prête.

```bash
python ps_r5_comm/sim/simulateur_carte.py                          # terminal 1 : la « carte »
python ps_r5_comm/sim/recepteur_test.py --consigne 150 --couple 3  # terminal 2 : un PC de test
```

Résultat attendu dans le terminal 2 : environ 1 000 trames par seconde, 0 perdue, et ω_L qui rejoint 150 rad/s.

## Avancement

| Étape | État |
|---|---|
| Proposition des interfaces (`docs/interfaces.md`) | proposée, à valider en équipe |
| Simulateur réseau de la carte (`sim/`) | fait, testé en local (1 000 trames/s, 0 perte) |
| Exemple de l'enseignant (DMA, mémoire partagée, lwIP) exécuté sur la ZUBoard | à faire |
| Tampon circulaire et décimation sur le R5 cœur 1 | à faire |
| Envoi UDP et réception des consignes (lwIP) | à faire |
| Liaison `top_10us` → interruption et registres AXI-Lite (avec fpga) | à faire |
