> Université de l'Itasy --- Licence 3 Informatique \| Systèmes & Réseaux

RAPPORT DE TP

Étudiant :

ANDRIANTSAFIDY Lalaina Elite

RAKOTOZAFIARISOA Fanomezantsoa Ny Aro Zo

Introduction

Ce TP nous place dans la position d\'un ingénieur système junior chargé de concevoir un serveur de fichiers distribué en C sur Linux.

[Partie 1 --- Serveur TCP Itératif]{.underline}

Le serveur itératif est le point de départ. Il crée un socket TCP avec socket(), active l\'option SO_REUSEADDR pour éviter l\'erreur « Address already in use » au redémarrage, lie le socket au port 9999 avec bind(), puis entre en écoute avec listen(backlog=10). Chaque connexion est acceptée par accept(), qui bloque jusqu\'à l\'arrivée d\'un client. Le serveur lit jusqu\'à 1024 octets, affecte un numéro séquentiel à la connexion et renvoie la réponse au format \[Connexion \#N\] Echo : \<message\>. Les erreurs de read() et write() sont traitées avec perror() sans interrompre le service --- le serveur reboucle simplement sur accept().

Comportement itératif

n serveur itératif n\'a qu\'un seul fil d\'exécution. Dès qu\'un client est accepté, le programme entre dans la boucle de traitement et ne revient à accept() qu\'après avoir fermé cette connexion. Les connexions suivantes sont placées dans la file du noyau (backlog), mais elles ne sont lues qu\'une par une. Si le premier client maintient la connexion ouverte, le second attend indéfiniment. C\'est la limite fondamentale du modèle.

*Lancement du serveur itératif sur le port 9999 :*

![](media/image1.png){width="5.3125in" height="0.53125in"}

*Premier client connecté --- réponse echo numérotée :*

![](media/image2.png){width="5.3125in" height="0.4375in"}  
*Second client en attente tant que le premier n\'est pas terminé :*

![](media/image3.png){width="5.3125in" height="0.4791666666666667in"}

[Partie 2 --- Serveur Concurrent avec fork()]{.underline}

Après chaque accept(), le serveur appelle fork(). Le fils ferme listenfd (il n\'en a pas besoin) et traite le client avant de se terminer avec exit(0). Le père ferme connfd (sinon le client ne recevra jamais le signal EOF) et reboucle immédiatement sur accept(). Les deux processus partagent initialement les mêmes descripteurs --- la fermeture explicite de chaque côté est donc indispensable.

Gestion des zombies --- SIGCHLD et waitpid().

Quand un fils se termine, il devient zombie si le père ne collecte pas son statut. Pour éviter cela, un gestionnaire SIGCHLD est installé avec sigaction(). Il appelle waitpid(-1, NULL, WNOHANG) dans une boucle while, collectant tous les fils terminés sans bloquer le père. Cette boucle est nécessaire car plusieurs SIGCHLD peuvent être fusionnés en un seul signal.

Compteur de connexions actives --- solution IPC.

Après fork(), père et fils ont chacun leur propre espace mémoire : une variable globale modifiée dans le fils n\'est pas visible du père. Nous utilisons un fichier temporaire /tmp/connexions.count comme mémoire partagée simple : le fils incrémente en écrivant le nouveau total, le père le lit. Pour des besoins plus avancés, la mémoire partagée POSIX (shm_open + mmap) ou un pipe anonyme seraient plus efficaces.

Test avec 8 clients simultanés --- analyse ps

.Le script shell lance 8 clients en parallèle (boucle for avec &). On observe dans ps aux un processus père (server_fork) et jusqu\'à 8 processus fils portant le même nom de programme. Chaque fils a son propre PID, son propre espace mémoire (VmRSS indépendant) et son propre descripteur de connexion. Dès qu\'un fils se termine, le gestionnaire SIGCHLD le collecte --- aucun zombie n\'apparaît dans ps (statut Z absent).

*8 clients simultanés --- le serveur fork crée un processus fils par connexion :*

![](media/image4.png){width="5.3125in" height="0.7395833333333334in"}

*Détail des PIDs fils et des connexions actives observés avec ps :*

![](media/image5.png){width="5.3125in" height="2.1041666666666665in"}

[Partie 3 --- Serveur Multi-threadé avec pthreads]{.underline}

Passage sécurisé du descripteur --- pourquoi &connfd est interdit.

Passer &connfd directement à pthread_create() provoque une race condition : le thread lit la valeur de connfd au moment où le main loop a déjà accepté une nouvelle connexion et écrasé connfd avec le nouveau descripteur. Le thread traiterait alors le mauvais client. La solution correcte est d\'allouer un entier dynamiquement (malloc), d\'y copier connfd, et de passer ce pointeur. Le thread libère la mémoire avec free() en début de fonction.

pthread_detach() --- cycle de vie propre.

Sans détachement, les ressources d\'un thread (pile, registres) restent allouées jusqu\'à ce qu\'un autre thread appelle pthread_join(). Comme nous ne faisons pas de join (le serveur ne sait pas quand un thread va se terminer), nous appelons pthread_detach(tid) juste après pthread_create(). Cela permet au noyau de libérer automatiquement les ressources dès la fin du thread.

Mutex sur connexions_actives --- thread-safety.

La variable globale connexions_actives est lue et modifiée par plusieurs threads simultanément. Sans protection, une lecture et une écriture concurrentes peuvent produire une valeur corrompue (race condition). Un pthread_mutex_t protège toute modification : le thread verrouille le mutex avant d\'incrémenter ou décrémenter, puis le déverrouille. La fonction afficher_statut() suit le même protocole pour garantir une lecture cohérente.

Pool de threads fixe --- MAX_THREADS = 16.

Un compteur global (protégé par mutex) suit le nombre de threads actifs. Avant chaque pthread_create(), on vérifie si ce compteur atteint MAX_THREADS=16. Si oui, le serveur envoie au client un message d\'erreur explicite (« Serveur saturé, réessayez ») et ferme la connexion sans créer de thread. Cela évite l\'épuisement des ressources sous charge extrême.

Comparaison mémoire fork vs threads sous 8 clients.

| Critère                   | fork() --- 8 processus        | pthreads --- 8 threads                |
|---------------------------|-------------------------------|---------------------------------------|
| VmRSS par unité           | \~2--4 Mo (copie COW)         | \~200--500 Ko (pile seule)            |
| Espace mémoire            | Indépendant par processus     | Partagé (1 seul processus)            |
| Latence création          | \~1--5 ms (fork + COW)        | \~0,05--0,2 ms (pthread_create)       |
| Partage de données        | IPC nécessaire (fichier, shm) | Direct (variables globales + mutex)   |
| Isolation en cas de crash | Bonne (fils isolé)            | Mauvaise (thread crash = tout plante) |

Sous 8 clients, la version threads consomme environ 8× moins de mémoire que la version fork. En revanche, un bug dans un thread peut corrompre les données d\'autres connexions --- un risque absent avec fork().

*Serveur threaded sous charge --- connexions actives et statut pool :*

![](media/image6.png){width="5.3125in" height="0.8541666666666666in"}

*Détail des threads et de la consommation mémoire mesurée via /proc/PID/status :*

![](media/image7.png){width="5.3125in" height="1.8645833333333333in"}

[Partie 4 --- Multiplexage I/O avec select() et poll()]{.underline}

Le serveur select() surveille un tableau clients\[\] de FD_SETSIZE descripteurs (initialisés à -1). À chaque itération, on reconstruit la fd_set en y ajoutant listenfd et tous les connfd actifs, puis on appelle select() avec un timeout de 5 secondes. Si listenfd est prêt, on accepte la connexion et on stocke le nouveau descripteur dans le premier slot libre de clients\[\]. Si un connfd existant est prêt, on lit les données ; si read() retourne 0 (déconnexion propre), on retire ce descripteur du tableau et on le ferme. Après chaque itération, le nombre de descripteurs surveillés est affiché. Aucun thread ni processus fils n\'est créé : un seul fil d\'exécution gère tous les clients.

Réponses aux 4 questions select() vs poll() :

1\. Limite fondamentale de select() absente dans poll().

select() utilise un fd_set de taille fixe limitée à FD_SETSIZE (généralement 1024 descripteurs). Il est impossible de surveiller un descripteur dont le numéro dépasse FD_SETSIZE-1. poll() utilise un tableau de struct pollfd alloué dynamiquement --- il n\'y a pas de limite liée au numéro de descripteur.

2\. Pourquoi FD_SETSIZE=1024 est un problème en production.

Sur un serveur qui accepte des milliers de connexions, les descripteurs alloués dépassent rapidement 1024. select() refusera de surveiller ces descripteurs sans retourner d\'erreur explicite, causant des connexions silencieusement ignorées. En production, cette limite est atteinte très rapidement sur un serveur web ou de messagerie.

3\. Pourquoi préférer poll() à select() sur 500 connexions.

Avec 500 connexions, select() doit copier et rescanner entièrement la fd_set à chaque itération, même pour les descripteurs inactifs. poll() ne parcourt que les entrées du tableau pollfd qui ont un événement signalé. Sur 500 connexions dont 5 sont actives, poll() est significativement plus efficace. De plus, poll() évite la reconstruction manuelle du fd_set à chaque appel.

4\. Syscall recommandée pour 10 000+ connexions (C10K).

epoll() (Linux) est la réponse au problème C10K. Contrairement à select() et poll() qui rescannent tous les descripteurs à chaque appel, epoll() maintient une liste d\'intérêt dans le noyau et ne retourne que les descripteurs réellement actifs. La complexité passe de O(n) à O(1) par événement. C\'est la base de serveurs comme nginx, Redis et Node.js.

*Serveur select() en fonctionnement --- descripteurs surveillés affichés à chaque itération :*![](media/image8.png){width="5.3125in" height="0.4375in"}

*Comportement sous charge avec plusieurs clients simultanés :*

![](media/image9.png){width="5.3125in" height="3.0104166666666665in"}

[Partie 5 --- Daemonisation et Gestion des Logs]{.underline}

Séquence de daemonisation.

Le premier fork() permet au père de se terminer --- le shell reprend la main et l\'utilisateur peut fermer le terminal. Le fils appelle setsid() pour créer une nouvelle session sans terminal de contrôle : il devient chef de session. Un deuxième fork() est nécessaire car le chef de session peut encore acquérir un terminal de contrôle en ouvrant un périphérique tty. Le second fils ne peut plus le faire. Ce second fils est le daemon définitif. Il exécute ensuite chdir(\"/\") pour ne pas bloquer le démontage de systèmes de fichiers, umask(0) pour contrôler les permissions des fichiers créés, et redirige stdin, stdout, stderr vers /dev/null pour couper tout lien avec le terminal.

Fichier PID et détection de double instance.

Au démarrage, le daemon tente de lire /tmp/myserverd.pid. Si le fichier existe et que le PID qu\'il contient correspond à un processus toujours en vie (kill(pid, 0) == 0), le daemon refuse de démarrer et journalise une erreur. Sinon, il écrit son propre PID dans ce fichier. Cette mécanique garantit qu\'une seule instance tourne à tout moment.

Logs avec syslog().

openlog(\"myserverd\", LOG_PID\|LOG_CONS, LOG_DAEMON) initialise syslog en début de programme. Toutes les sorties passent ensuite par syslog() avec le niveau adapté : LOG_INFO pour les connexions acceptées, LOG_WARNING pour les déconnexions brutales, LOG_ERR pour les erreurs fatales (fork() échoué, bind() impossible). En mode daemon, printf() est inutilisable car stdout est redirigé vers /dev/null. La configuration rsyslog redirige les messages facility LOG_DAEMON vers /var/log/myserverd.log.

*Daemon démarré --- PID écrit dans /tmp/myserverd.pid, logs visibles via tail -f :*![](media/image10.png){width="5.3125in" height="2.65625in"}

*Extrait /var/log/myserverd.log : connexion acceptée, message reçu, déconnexion :*

![](media/image11.png){width="5.3125in" height="0.4375in"}

[Partie 6 (Bonus) --- Intégration inetd]{.underline}

Rôle d\'inetd.

inetd est un super-serveur : il écoute en permanence sur les ports définis dans /etc/inetd.conf et ne lance le serveur applicatif qu\'à l\'arrivée d\'une connexion. La création du socket, bind(), listen() et accept() sont entièrement gérés par inetd. L\'avantage est économique : un seul processus (inetd) surveille des dizaines de ports, au lieu d\'avoir autant de daemons dormants que de services. Les ressources ne sont consommées que lors d\'une connexion réelle.

Version compatible inetd.

Le programme inetd-compatible ne crée aucun socket. Il lit sur stdin et écrit sur stdout --- inetd se charge de rediriger ces flux vers la socket TCP. Il suffit d\'une boucle read(STDIN_FILENO)/write(STDOUT_FILENO). La ligne à ajouter dans /etc/inetd.conf est :

9998 stream tcp nowait nobody /chemin/vers/echoserver echoserver

inetd vs daemon autonome --- comparaison.

| Critère                  | inetd vs daemon autonome                                                                             |
|--------------------------|------------------------------------------------------------------------------------------------------|
| Ressources à l\'arrêt    | inetd : quasiment nulles (processus dormant). Daemon : mémoire résidente permanente.                 |
| Latence au premier appel | inetd : latence de fork() + exec() à chaque connexion (\~5--10 ms). Daemon : immédiat.               |
| Connexions simultanées   | inetd (nowait) : un processus par connexion, contrôle limité. Daemon : contrôle total (pool, mutex). |
| Cas d\'usage             | inetd : services rares (telnet, rsh legacy). Daemon : services fréquents (HTTP, BDD).                |

Conclusion --- Quel modèle pour la production ?

Pour une charge élevée, le modèle pthreads avec pool fixe (Partie 3) est le meilleur compromis : moins de mémoire que fork(), partage direct des structures, et refus de connexion si saturé. Pour C10K, on passe à epoll() --- la seule approche O(1) par événement, sans créer ni processus ni thread par connexion. Le daemon (Partie 5) s\'applique à tous ces modèles orthogonalement : c\'est la façon dont le serveur s\'intègre au système d\'exploitation, indépendamment de son modèle de concurrence.
