# Flashback en réseau

Le serveur relaie les événements de scénario ; chaque client fait tourner sa propre simulation. Le programme conserve aussi le mode hors réseau `flashback`.

## Construction et lancement

`make network` utilise les en-têtes du dépôt et construit l’archive de débogage locale au besoin.

```sh
cd misc/programs/toys/flashback
make network
./flashback-network --server 6502
```

Lancer les trois joueurs dans des terminaux séparés.

```sh
./flashback-network --client alice 127.0.0.1 6502
./flashback-network --client bob 127.0.0.1 6502
./flashback-network --client carol 127.0.0.1 6502
```

Pour inclure un arbitre local, le lancer avant le dernier des trois joueurs.

```sh
./flashback-network --headless arbiter 127.0.0.1 6502
```

Les comptes de démonstration sont préchargés dans `network_main.cpp`. `alice`, `bob` et `carol` ont les deux droits. `arbiter` reçoit seulement. `outsider` peut s’authentifier et reste en dehors du groupe. Les secrets de ces comptes de démonstration sont fixes. L’application réelle continue de fournir ses comptes par son mécanisme existant.

Après authentification, chaque client signale qu’il est prêt. Le serveur admet les trois joueurs et l’arbitre prêt à cet instant dans le groupe puis leur envoie `START`. Les commandes de jeu et l’horloge locale sont activées à la réception de ce départ au tick zéro. Un client qui arrive ensuite doit attendre une nouvelle partie.

Le premier groupe a l’identifiant 1. Le serveur active l’écho vers l’origine pour que tous les clients, y compris celui qui propose l’action, appliquent la même livraison identifiée par le serveur. Une action n’est donc pas appliquée deux fois localement.

## Commandes

Le plateau réseau est vide au départ. Après `START`, Alice peut créer les 32 balles rouges, Bob les 32 vertes et Carol les 32 bleues. Chaque client simule ensuite les balles présentes sur le plateau.

| Touche du client graphique | Événement proposé |
| --- | --- |
| F4 | Créer le lot de balles de son joueur au tick courant. |
| F5 | Basculer le premier mur, vingt ticks auparavant, dans la fenêtre conservée. |
| F6 | Basculer le deuxième mur, quarante ticks auparavant. |
| F7 | Basculer le troisième mur, quatre-vingts ticks auparavant. |
| F8 | Activer les trois murs ou les retirer en remontant d’une demi-fenêtre d’historique au maximum, soit 512 ticks par défaut. |
| Échap | Quitter. |

Le serveur relaie ces données sans les interpréter. Les événements métier commencent par `F B`, le type, un octet de valeur, quatre octets réservés nuls et le tick sur 64 bits en ordre grand-boutiste. Le type 1 contient un masque de murs de 0 à 7 sur un total de 16 octets. Le type 2 contient l’indice du lot de 0 à 2 et se termine par la graine sur 64 bits en ordre grand-boutiste, pour un total de 24 octets. Le type 3 contient l’indice d’un mur de 0 à 2 sur 16 octets. Le rejeu inverse l’état de ce mur au tick indiqué.

On peut lancer le serveur et un client sans fenêtre.

```sh
make headless
./flashback-network-headless --server 6502
./flashback-network-headless --headless alice 127.0.0.1 6502
```

Les clients en mode `--headless` avancent à la demande. Alice peut essayer ces commandes après réception de `START`.

```text
spawn 0 111
step 100
wall 0 7
toggle 15 2
state
quit
```

`spawn TICK SEED` envoie la création du lot du joueur à ce tick, avec une graine entière de 64 bits. `wall T M` envoie un masque de murs daté. `toggle T MUR` bascule le mur numéroté de 1 à 3 au tick T. `rewind-walls` reproduit F8. `step N` avance de N ticks et affiche l’état. `state` affiche le nom, le tick, l’empreinte, le masque actuel et le nombre de balles rouges, vertes puis bleues. La simulation graphique avance à 50 ticks par seconde. Pour comparer deux empreintes, placer les copies au même tick après réception des mêmes événements. Le mode sans fenêtre est aussi disponible dans le binaire graphique.

## Simulation et historique

Les positions, vitesses et collisions des balles utilisent des entiers. À la création de chaque lot, un générateur entier initialise les positions et vitesses à partir de la graine de l’événement et des dimensions 1440 × 900. Dans la démo réseau, deux balles de couleurs différentes qui se rapprochent à distance de contact échangent leurs vitesses. Les paires sont parcourues dans l’ordre des emplacements des balles.

Les emplacements des balles sont réservés à l’avance. Le lot et l’indice dans le lot identifient chaque balle, qui conserve son `Frame<BallBase>` et les conversions implicites existantes. Un `Frame<FlashbackState>` conserve le masque des trois murs et l’identifiant de l’émetteur de chaque lot actif. Au rejeu, les lots sont absents jusqu’à leur tick de création. Pour chaque lot, la première création dans l’ordre du scénario est celle qui prend effet.

Les événements sont classés par `(tick, identifiant commun du message)`. Une réception tardive dans la fenêtre conservée remet l’horloge au tick concerné, restaure les états, puis rejoue jusqu’au présent. Deux événements du même tick produisent ainsi le même résultat quel que soit leur ordre d’arrivée. Un même identifiant déjà reçu est ignoré s’il porte le même événement ; un contenu différent pour cet identifiant est refusé.

Les événements antérieurs à l’historique utilisable sont retirés du journal ; leur effet demeure dans les états sauvegardés. Le journal est plafonné à 4 096 événements et le futur accepté à quatre fois `MAX_HISTORY`. La construction du jouet utilise `MAX_HISTORY=1024`, soit environ vingt secondes à 50 Hz pour les balles. Le besoin mémoire reste proportionnel au nombre d’objets et à cette capacité.

## Limites de cette première démo

Le groupe se constitue au départ. Les clients font ensuite progresser leur propre horloge. F8 réserve la moitié de l’historique pour absorber les écarts entre ces horloges et le temps de transit. Une arrivée tardive ou une reprise après déconnexion nécessite une nouvelle partie.

Un événement reçu avant l’état le plus ancien, trop loin dans le futur ou après dépassement du journal est refusé explicitement. Le client affiche `RESYNC_REQUIRED` et arrête la démo plutôt que de poursuivre avec un scénario incomplet. Un échec de relais vers un membre est signalé ; le client émetteur arrête également sa simulation sur cet échec. La réparation du scénario ou l’exclusion d’un joueur reste une décision du jeu.

Les empreintes affichées servent à comparer les états, sans rôle cryptographique. Le serveur attribue un ordre partagé mais ne valide pas la légalité métier des événements ; le client arbitre est le point d’extension pour cette validation.

## Test de rejeu

Depuis la racine du dépôt, lancer `python3 tests/regression/check_group.py`. Le test suspend la lecture réseau d’Alice pendant l’envoi du lot vert de Bob au tick 25. Alice avance jusqu’au tick 70 avec les lots rouge et bleu. À la réception du lot vert, la trajectoire d’une rouge est corrigée et l’empreinte d’Alice rejoint celles des autres joueurs et de l’arbitre. L’essai en processus séparés vérifie aussi que les joueurs attendent `START`, que deux bascules au même tick s’appliquent et que F8 converge avec un tick d’écart entre clients après remplissage de l’historique.
