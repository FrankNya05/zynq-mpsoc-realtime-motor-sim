# gui_python

Interface de supervision sur PC (sections 3.1 et 3.2 de l'énoncé).

- Réception en temps réel des données de la carte par Ethernet (UDP)
- Affichage du courant d'induit `i_a` et des vitesses `ω_m` (rotor) et `ω_L` (charge)
- Réglage de la consigne de vitesse de la charge (rad/s ou tr/min) et du couple résistif (5 N·m par défaut),
  refusé avec un message s'il sort des bornes acceptées par la carte (0–200 rad/s, 0–50 N·m)
- Consigne tracée en escalier, avec un trait vertical pointillé à chaque envoi
- Enregistrement CSV des échantillons, pour superposer `i_a(t)` et `ω_L(t)` à la simulation Simulink (validation du rapport)
- **Essai échelon** : enregistrement CSV et échelon (de vitesse ou de couple) envoyé à un instant connu, puis calcul
  automatique du temps de réponse, du dépassement et de l'erreur statique

Le panneau de droite a deux onglets : **Commande** (consignes, valeurs actuelles, affichage) et
**Validation** (enregistrement CSV, essai échelon).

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
| `interface.py` | Fenêtre Tkinter : courbes matplotlib, saisie et vérification des consignes, état de la liaison, enregistrement CSV, déroulement de l'essai échelon |
| `analyse.py` | Calcul des performances d'un essai échelon (sans interface graphique, testable seul) |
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
| Bornes 0–200 rad/s et 0–50 N·m vérifiées avant l'envoi | Mêmes bornes que la tâche de réception du R5 cœur 1 (`ps_r5_comm/r5_comm/src/config_r5_comm.h`), qui ignore une trame hors bornes sans répondre. Sans ce contrôle, l'interface afficherait « Envoyé » pour une consigne jamais appliquée. |
| Consigne en escalier datée en temps de simulation | Chaque envoi est daté par le dernier échantillon reçu (`num_pas × 10 µs`) : la marche tombe au même instant que la réaction de `ω_L`. |
| Trame de consigne avec les deux valeurs | Format imposé (8 octets) : modifier une valeur renvoie aussi la valeur actuelle de l'autre. |

## Fichier CSV

Une ligne par échantillon reçu (1 000 lignes/s) :
`num_pas, t_s, i_a_A, omega_m_rad_s, omega_L_rad_s, consigne_omega_L_rad_s, couple_resistif_N_m`.
Les deux dernières colonnes donnent la dernière consigne envoyée, ce qui permet de repérer l'instant des échelons
de vitesse et de couple pour la comparaison avec Simulink.

## Essai échelon (onglet Validation)

Préparation : envoyer les consignes de départ (onglet Commande) et attendre le régime établi.

1. Choisir **Vitesse** (nouvelle consigne `ω_L*`) ou **Couple** (nouveau couple résistif `T_L`), la valeur finale
   et la durée d'enregistrement après l'échelon, puis **Lancer l'essai** et choisir le nom du fichier CSV.
2. L'interface enregistre **1 s** d'état initial, envoie l'échelon, puis enregistre la durée choisie.
   Les boutons d'envoi sont désactivés pendant l'essai.
3. À la fin, une fenêtre affiche les résultats ; ils sont aussi écrits dans `<nom>_resultats.txt`, à côté du CSV.

L'instant de l'échelon est celui du dernier échantillon reçu au moment de l'envoi (temps de simulation de la carte).
Il précède l'application réelle de la consigne de la latence réseau et de la tâche de réception du R5, soit
quelques millisecondes au plus : c'est l'incertitude sur l'instant de l'échelon.

| Grandeur (`analyse.py`) | Définition |
|---|---|
| Valeur finale | Moyenne de `ω_L` sur les 10 % derniers échantillons de l'essai |
| Temps de réponse à 5 % | Temps, depuis l'échelon, après lequel `ω_L` reste à ±5 % de la variation autour de la valeur finale |
| Dépassement | Plus grand écart au-delà de la valeur finale, en % de la variation |
| Erreur statique | Consigne − valeur finale (en rad/s et en %) |
| Échelon de couple | Écart maximal de `ω_L`, temps de rétablissement à ±2 % de la consigne, `i_a` avant et après |

Si `ω_L` évolue encore à la fin de l'essai, une remarque l'indique : les valeurs ne sont alors pas fiables et il
faut allonger l'essai.

## Essais réalisés

| Essai | Résultat |
|---|---|
| Avec `simulateur_carte.py` en local | ≈ 1 000 trames/s, 0 perdue, 0 mal formée |
| Envoi d'une consigne de 1 200 tr/min et 2,5 N·m | Le simulateur reçoit 125,7 rad/s et 2,50 N·m ; `ω_L` rejoint la consigne |
| Enregistrement CSV pendant 4 s | ≈ 4 000 lignes, colonnes conformes |
| Avec la ZUBoard, système complet (FPGA + A53 + R5 0 + R5 1) | 1 000 trames/s, 0 perdue sur plus de 220 000 trames ; consignes suivies (`ω_L` à 50 puis 100 rad/s) ; `T_L` = 8 N·m → `i_a` = 26,60 A (attendu 26,67 A) |
| Consignes hors bornes (300 rad/s ; 80 N·m) | Refusées avec un message, rien n'est envoyé |
| Essai échelon de vitesse 80 → 150 rad/s avec le simulateur (τ = 0,3 s) | Temps de réponse à 5 % : 0,90 s (théorique 3τ = 0,90 s) ; dépassement 0 % ; erreur statique 0,005 rad/s |
| `analyse.py` sur une réponse du 2ᵉ ordre (ζ = 0,5, ω_n = 20 rad/s) | Dépassement 16,30 % (théorique 16,30 %) ; temps de réponse à 5 % : 0,265 s (calcul direct 0,264 s) |
| Essai échelon de couple 5 → 8 N·m avec le simulateur | Déroulement, CSV et fichier de résultats corrects (le simulateur ne modélise pas l'effet du couple sur la vitesse) |
