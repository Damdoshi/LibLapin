# Relais de groupe authentifié

Le relais utilise les commandes standard LibLapin et les transports existants. Le serveur lit l’enveloppe de routage, puis copie les données applicatives vers les membres autorisés du groupe. Il ne simule pas le jeu. Un arbitre peut être un client normal connecté à `127.0.0.1`.

## Identités : réutiliser les comptes, isoler chaque connexion

Les comptes et leurs secrets restent fournis par l’application, par le moyen de provisionnement existant. Le relais n’ajoute ni base de comptes ni échange du mot de passe original.

Lorsqu’un `CHALLENGE_REQUEST` valide nomme un compte connu :

```c
t_bunny_identity *session = bunny_network_bind_identity(peer, account);
```

Cette fonction copie le compte dans le pair réseau, remplace `info` par ce pair et initialise l’échange côté serveur en attente d’authentification. Elle ne copie pas une éventuelle validation d’une autre connexion. Traiter ensuite les commandes avec `bunny_handle_standard_command(session, ...)` comme auparavant.

Récupérer le contexte au début de chaque message avec `bunny_network_get_identity(peer)`. Le pointeur est emprunté jusqu’à la dissociation ou fermeture du pair. Il peut devenir invalide si un callback ferme ce pair ; le réacquérir après un appel susceptible d’exécuter un callback. Une seconde association sur la même connexion renvoie `EALREADY` ; dissocier explicitement avec `bunny_network_unbind_identity` pour changer de compte.

Après `BIS_IDENTITY_CONFIRMED`, `bunny_network_get_participant(peer)` renvoie l’identifiant serveur de cette connexion. Avant validation, elle renvoie zéro. Les identifiants de participants sont distincts pour deux connexions utilisant un même compte. Ils ne sont jamais réutilisés pendant la vie du gestionnaire réseau. La fermeture, l’échéance de transport ou la dissociation supprime le participant des groupes. Une réutilisation ultérieure de la même adresse ne conserve pas ces droits.

## Groupes : administration locale au serveur

```c
t_bunny_group_id group = bunny_network_group_create(false);
bunny_network_group_set_member(group, participant_a, BGR_SEND | BGR_RECEIVE);
bunny_network_group_set_member(group, participant_b, BGR_SEND | BGR_RECEIVE);
bunny_network_group_set_member(group, arbiter, BGR_RECEIVE);
```

Le booléen de création active ou non l’écho vers l’émetteur. Il faut aussi `BGR_RECEIVE` pour recevoir cet écho. Avec `false`, A émet et seuls les autres membres ayant le droit de réception reçoivent.

`bunny_network_group_set_member` définit les droits ; zéro retire le membre. L’admission exige un participant actuellement authentifié. Un client ne peut ni s’inscrire lui-même, ni administrer le groupe, ni fournir une adresse de destination. Les groupes sont limités à 128 et les appartenances à 256 par groupe. Un dépassement est refusé avec `ENOBUFS`.

`bunny_network_group_destroy` supprime le groupe. Les identifiants de groupes ne sont pas réutilisés dans la vie du gestionnaire. Les messages déjà acceptés en file peuvent encore parvenir à leurs destinataires après une modification des appartenances ; les nouvelles demandes utilisent les droits actuels.

## Envoi et réception

Le client utilise son identité existante, avec `auth_side = BAS_CLIENT` et `validated = BIS_IDENTITY_CONFIRMED` :

```c
uint64_t request = bunny_network_group_write(&me, group, data, size,
                                             true, BH_DJB2, BS_XOR);
```

Le résultat non nul identifie la demande mise en file localement. Zéro signifie un refus immédiat, expliqué par `errno`. Le corps applicatif est limité à 1 024 octets ; aucun découpage n’est ajouté. Ouvrir le transport avec `BUNNY_NETWORK_GROUP_MAX_PACKET_SIZE` comme taille utile maximale. RUDP et TCP avec préfixe de taille sont pris en charge ; TCP immédiat ne fournit pas à lui seul les frontières de commande nécessaires.

Côté serveur, `bunny_handle_standard_command` reconnaît `BSCT_GROUP_SEND`. Il exige le contexte authentifié associé au pair et son droit d’émission dans le groupe. Il choisit les destinataires, attribue `sender` depuis la connexion et un identifiant logique `message` commun à toutes les copies. Le client ne fournit pas ces deux champs.

Côté client, le même gestionnaire déchiffre et vérifie `BSCT_GROUP_MESSAGE` ou `BSCT_GROUP_RESULT`, puis renvoie `BSCH_TO_BE_DONE`. Décoder avec :

```c
t_bunny_group_message message;
if (bunny_network_group_read(command, size, &message)) {
  /* message.group, sender, request, message et données applicatives. */
}
```

Le champ `data` est une vue empruntée dans le paquet traité. Copier ou traiter le contenu avant `bunny_free` du paquet. Les messages de groupe reçus côté client exigent aussi que son identité soit confirmée. Le serveur refuse les commandes de livraison/résultat envoyées par un client, ce qui empêche une boucle de relais ou l’annonce d’une fausse origine.

## Sens des notifications

| Résultat | Signification |
| --- | --- |
| Retour non nul de `bunny_network_group_write` | La bibliothèque locale a accepté une copie. |
| ACK RUDP client → serveur | Le transport serveur a reçu la demande. |
| `BGS_ACCEPTED` | Le serveur a traité la demande ; `recipients` donne le nombre de cibles, `queued` le nombre de copies acceptées en file. |
| `BGS_REJECTED` | Aucune copie tentée : groupe absent ou absence du droit d’émission, signalés par `EACCES`. |
| `BGS_DELIVERY_FAILED` | Échec immédiat ou ultérieur vers `recipient`, avec le même `group`, `request` et `message`, et un code d’erreur. |
| `BGS_REPORT_FAILED` | Callback serveur seulement : le résultat n’a pas pu être envoyé à l’origine. |
| `BGS_QUEUED`, `BGS_SENT`, `BGS_ACKNOWLEDGED` | Callback serveur seulement : progression de la copie vers un destinataire ; l’ACK concerne le transport RUDP distant. |

Installer l’observateur côté serveur avec `bunny_network_set_group_response(callback, data)`. Les résultats ordinaires sont aussi transmis au client émetteur ; les progressions positives par destinataire restent locales au serveur et n’ajoutent aucun trafic de contrôle.

Un ACK du transport ne signifie pas que la mécanique du client a appliqué l’événement. Le relais ne rajoute pas de confirmation applicative « tous les joueurs ont simulé cette action ». Les identifiants permettent au jeu d’ajouter ce contrat s’il en a besoin.

Les échecs vers un membre n’empêchent pas les autres copies. Une file d’origine pleine ou une déconnexion peut aussi empêcher l’envoi du rapport ; l’observateur serveur reçoit alors `BGS_REPORT_FAILED`. Les callbacks peuvent modifier les groupes ou fermer des pairs et ne doivent pas lever d’exception. La destruction du gestionnaire ne distribue pas de callbacks, comme pour les notifications de transport.

## Clair et chiffré

Les six commandes existantes — heartbeats et authentification — restent en clair. Les nouvelles commandes de groupe peuvent être en clair ou chiffrées. Le choix d’un envoi est repris sur les copies et les résultats, avec le secret propre à chaque liaison. Le serveur déchiffre/rechiffre l’enveloppe et le corps ; il n’interprète pas le contenu métier. Tous les participants de cet exemple utilisent les mêmes algorithmes sélectionnés, `BH_DJB2` et `BS_XOR`.

L’en-tête commun, le type, la date et `mask_source` restent en clair. DJB2 et les chiffrements historiques sont conservés ; cette version n’ajoute pas de nouvelle primitive cryptographique.

## Format des trois nouvelles commandes

La base des commandes applicatives reste **6**, pour conserver leurs numéros existants. Les valeurs `0x7fffff00` à `0x7fffffff` sont désormais réservées aux extensions standard ; SEND, MESSAGE et RESULT utilisent les trois premières. Les anciennes commandes 0 à 5 gardent leur format.

Les nouvelles commandes utilisent l’en-tête commun chiffrable de 16 octets. Le corps commence par les octets `L`, `G`, `1`, `0`. Tous les entiers du corps sont encodés en grand-boutiste ; les structures locales `t_bunny_group_message` et `t_bunny_group_result` ne doivent pas être transmises avec `memcpy`.

| Commande | Champs du corps après les quatre octets de version | Taille totale |
| --- | --- | --- |
| SEND (`0x7fffff00`) | groupe u64, demande u64, longueur u32, données | 40 + longueur |
| MESSAGE (`0x7fffff01`) | groupe u64, demande u64, origine u64, message u64, longueur u32, données | 56 + longueur |
| RESULT (`0x7fffff02`) | groupe u64, demande u64, origine u64, message u64, destinataire u64, statut u32, erreur u32, cibles u32, mises en file u32 | 76 |

Le serveur choisit les identifiants communs dans l’ordre de traitement des demandes acceptées. La livraison RUDP peut être désordonnée ; le jeu doit trier les événements selon ses propres règles, par exemple `(tick, message)`. Les retransmissions et la déduplication restent celles de chaque liaison RUDP, sans transport fiable supplémentaire.

Les contrôles portent sur les versions, tailles exactes, longueurs bornées, directions, identités et droits. Les valeurs nulles d’identifiants sont réservées. Les compteurs 64 bits refusent un nouvel identifiant après épuisement plutôt que de réutiliser zéro. Les structures de l’en-tête commun historique restent dépendantes de leur ABI existante ; le format du nouveau corps ne corrige pas cette limite antérieure.

## Boucle sans fenêtre

Les fonctions déjà implémentées `bunny_network_poll`, `bunny_network_read`, `bunny_network_inbox` et `bunny_network_outbox` sont maintenant déclarées dans l’en-tête public. Elles permettent un serveur sans boucle graphique. Le délai de `poll` est exprimé en millisecondes ; `read` transfère les données à libérer avec `bunny_free`. Utiliser toutes les API sur le même thread.
