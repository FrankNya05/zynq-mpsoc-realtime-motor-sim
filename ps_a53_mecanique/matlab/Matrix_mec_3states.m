
clear;
clc;
close all;

%% 1. Paramètres mécaniques

Jm = 0.014;     % Inertie du rotor (kg.m^2)
Jl = 0.05;      % Inertie de la charge (kg.m^2)
ks = 0.3;       % Raideur de l'arbre (N.m/rad)
Bml = 0.25;     % Amortissement de l'arbre (N.m.s/rad), comme Matrix_mec.m et le Simulink
B = Bml;        % nom conserve pour la sauvegarde MEC_3states.mat
kt = 0.3;       % Constante de couple du moteur (N.m/A)
TL = 5;         % Couple résistif de base (N.m)

Ts = 10e-6;     % Pas de calcul mécanique de 10 us

%% 2. Représentation d'état

% Variables d'état :
% x(1) = wm     : vitesse angulaire du rotor (rad/s)
% x(2) = wl     : vitesse angulaire de la charge (rad/s)
% x(3) = thetaS : angle de torsion de l'arbre (rad)

% Entrées du système :
% u(1) = Te : couple électromagnétique (N.m)
% u(2) = TL : couple résistif de la charge (N.m)

% Matrice d'état du système continu
% Frottement dans l'arbre : Bml*(wm - wL) freine le rotor et entraine la charge
% (equations de Matrix_mec.m et du Simulink fourni ; la figure 3 de l'enonce
% montre B*wL vers le bati, ecart signale au professeur).
Am = [-Bml/Jm   Bml/Jm   -ks/Jm;
       Bml/Jl  -Bml/Jl    ks/Jl;
       1       -1         0];

% Matrice des entrées
Bm = [1/Jm      0;
      0        -1/Jl;
      0         0];

% Matrice des sorties
Cm = eye(3);

% Matrice de transmission directe
Dm = zeros(3,2);

%% 3. Création du modèle mécanique continu

sysm = ss(Am, Bm, Cm, Dm);

%% 4. Discrétisation par la méthode de Tustin

% Conversion du modèle continu en modèle discret
% avec un pas de calcul de 10 microsecondes
sysdm = c2d(sysm, Ts, 'tustin');

% Extraction des matrices discrètes
Amd = sysdm.A;
Bmd = sysdm.B;
Cmd = sysdm.C;
Dmd = sysdm.D;

%% 5. Affichage des matrices

% Affichage avec une précision numérique élevée
format long g

disp('Matrices du modèle continu :');
Am
Bm

disp('Matrices du modèle discret :');
Amd
Bmd
Cmd
Dmd

%% 6. Vérification de la stabilité

% Calcul des pôles du système discret
disp('Pôles du système discret :');
poles = eig(Amd)

% Calcul du module maximal des pôles
% Le système est asymptotiquement stable si tous
% les pôles ont un module strictement inférieur à 1
disp('Module maximal des pôles :');
max_pole = max(abs(poles))

%% 7. Sauvegarde du modèle mécanique

% Sauvegarde des matrices et des paramètres mécaniques
% dans un fichier MATLAB pour une utilisation ultérieure
save('MEC_3states.mat', ...
     'Am', 'Bm', 'Cm', 'Dm', ...
     'Amd', 'Bmd', 'Cmd', 'Dmd', ...
     'Jm', 'Jl', 'ks', 'B', ...
     'kt', 'TL', 'Ts');

disp('Matrices mécaniques sauvegardées avec succès.');
