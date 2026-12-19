# gui_python

Interface de supervision sur PC (sections 3.1 et 3.2 de l'énoncé).

- Réception en temps réel des données de la carte par Ethernet (UDP)
- Affichage du courant d'induit `i_a` et des vitesses `ω_m` (rotor) et `ω_L` (charge)
- Réglage de la consigne de vitesse de la charge (rad/s ou tr/min) et du couple résistif (5 N·m par défaut)
- Enregistrement CSV des échantillons, pour superposer `i_a(t)` et `ω_L(t)` à la simulation Simulink (validation du rapport)

Le protocole (adresses, ports, format des trames, décimation) est celui de [`docs/interfaces.md`](../docs/interfaces.md),
repris tel quel dans `communication.py`.

## Installation

Python 3.9 ou plus récent (Tkinter est inclus dans l'installateur Windows de python.org).

```bash
pip install -r gui_python/requirements.txt
```

## Utilisation

```bash
cd gui_python
python main.py                       # avec la carte (192.168.1.10)
python main.py --carte 127.0.0.1     # avec le simulateur, sur le même PC
```

Avec la carte : régler la carte réseau du PC en IP fixe **192.168.1.1 / 255.255.255.0** et, au premier lancement,
autoriser Python dans le pare-feu Windows (réseaux privés), sinon les trames UDP entrantes sont bloquées.

Sans la carte : lancer d'abord le simulateur du module r5-comm dans un autre terminal.

```bash
python ps_r5_comm/sim/simulateur_carte.py      # terminal 1 : la « carte »
python gui_python/main.py --carte 127.0.0.1    # terminal 2 : l'interface
```

Résultat attendu : bandeau vert « Réception OK », environ 1 000 trames/s, 0 perdue ; après l'envoi d'une
consigne, `ω_L` rejoint la ligne pointillée.

## Organisation du code

| Fichier | Rôle |
|---|---|
| `communication.py` | Socket UDP, thread de réception, décodage des trames, comptage des pertes, envoi des consignes |
| `interface.py` | Fenêtre Tkinter : courbes matplotlib, saisie des consignes, état de la liaison, enregistrement CSV |
| `main.py` | Lecture des options (`--carte`, ports), création de la liaison et de la fenêtre |

```
 carte (R5 cœur 1)                          PC
 ─────────────────                          ──────────────────────────────────────────────
 UDP → port 5005  ── trame 16 o / 1 ms ──►  thread de réception ──► file (queue.Queue)
                                                                        │  vidée toutes les 50 ms
 UDP ← port 5006  ◄── trame 8 o ─────────   bouton « Envoyer »        fenêtre Tkinter : courbes,
                                                                    valeurs, CSV, état liaison
```

## Choix de conception

| Choix | Justification |
|---|---|
| UDP | Pas de connexion ni de retransmission, donc pas de retard ajouté ; perdre un point d'affichage est sans conséquence. Les pertes sont tout de même comptées et affichées. |
| Thread de réception séparé | `recvfrom()` est bloquant : dans la boucle de la fenêtre, il la figerait. Le thread ne fait que recevoir et décoder. |
| File `queue.Queue` entre les deux | Échange sûr entre threads : Tkinter ne doit être appelé que depuis son propre thread. |
| Rafraîchissement toutes les 50 ms | 20 images/s suffisent à l'œil ; redessiner à chaque trame (1 000/s) chargerait inutilement le PC. Les 50 échantillons reçus entre deux rafraîchissements sont tous conservés. |
| Historique de 10 s (`deque` de 10 000 points) | Mémoire bornée : les échantillons les plus anciens sont oubliés automatiquement. |
| Détection des pertes par `num_pas` | La carte envoie 1 pas sur 100 : deux trames consécutives diffèrent de 100. Un saut plus grand signale des trames perdues ; un retour en arrière signale une carte relancée (l'historique est alors vidé). |
| Axe du temps = `num_pas × 10 µs` | Temps de simulation de la carte, et non l'heure de réception du PC : les retards du réseau ne déforment pas les courbes. |
| Consignes toujours envoyées en rad/s | Format de `docs/interfaces.md` ; la conversion tr/min → rad/s (× 2π/60) est faite par l'interface. |
| Consigne de vitesse ≥ 0 et couple ≥ 0 | Le convertisseur abaisseur ne fournit pas de tension négative : il ne peut ni freiner ni inverser le moteur. |
| Trame de consigne avec les deux valeurs | Format imposé (8 octets) : modifier une valeur renvoie aussi la valeur actuelle de l'autre. |

## Fichier CSV

Une ligne par échantillon reçu (1 000 lignes/s) :
`num_pas, t_s, i_a_A, omega_m_rad_s, omega_L_rad_s, consigne_omega_L_rad_s, couple_resistif_N_m`.
Les deux dernières colonnes donnent la dernière consigne envoyée, ce qui permet de repérer l'instant des échelons
de vitesse et de couple pour la comparaison avec Simulink.

## Essais réalisés

| Essai | Résultat |
|---|---|
| Avec `simulateur_carte.py` en local | ≈ 1 000 trames/s, 0 perdue, 0 mal formée |
| Envoi d'une consigne de 1 200 tr/min et 2,5 N·m | Le simulateur reçoit 125,7 rad/s et 2,50 N·m ; `ω_L` rejoint la consigne |
| Enregistrement CSV pendant 4 s | ≈ 4 000 lignes, colonnes conformes |
| Avec la ZUBoard | à faire, lorsque le R5 cœur 1 envoie ses trames |
