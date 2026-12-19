%PARAMETRES_ASSERVISSEMENT  Paramètres du modèle asservissement_cascade.slx.
%
%   Exécuté automatiquement au lancement de la simulation (InitFcn du modèle).
%   Toutes les valeurs du modèle sont définies ici, au même endroit, avec leur unité.

%% Emplacement des fichiers de l'enseignant (non versionnés)
% Dossier contenant Buck_SPS.slx. À adapter si le dossier change de place.
dossier_prof = 'C:\Real_time_projects\GEI-1093_Projet\Fichier matlab 2021a\Buck Matrice';

%% Pas de calcul [s]
Ts_elec = 200e-9;   % modèle électrique (FPGA)
Ts_meca = 10e-6;    % modèle mécanique (A53)
Ts      = Ts_meca;  % nom utilisé par certains blocs repris du modèle de l'enseignant
Ts_courant = 50e-6; % boucle de courant (décision D1 : 50 µs = option B, 10 µs = option A)
Ts_vitesse = 1e-3;  % boucle de vitesse (décision D2 : multiple entier de Ts_courant, ici 20 fois)

%% Moteur et convertisseur
R    = 0.00908;   % résistance d'induit [ohm]
L    = 420e-6;    % inductance d'induit [H]
ke   = 0.3;       % constante du moteur [V.s/rad] = [N.m/A]
Vdc  = 100;       % tension continue du buck [V]
fsw  = 20e3;      % fréquence de la MLI [Hz]
Lb   = 1e-4;      % inductance du filtre du buck [H]
Cb   = 30e-4;     % condensateur du filtre du buck [F]
e_regime = ke*100;% f.c.é.m. à 100 rad/s [V], constante dans le modèle moyen

%% Mécanique
Jmotor = 0.014;   % inertie du rotor [kg.m^2]
Jload  = 0.05;    % inertie de la charge [kg.m^2]
Bml    = 0.25;    % amortissement de l'arbre [N.m.s/rad]
Ks     = 0.3;     % raideur de l'arbre [N.m/rad]
T_res  = 5;       % couple résistif par défaut [N.m]

%% Point de fonctionnement à 100 rad/s (conditions initiales des essais du modèle moyen)
i_regime = T_res/ke;               % courant qui équilibre le couple résistif [A]
v_regime = e_regime + R*i_regime;  % tension moyenne nécessaire aux bornes du moteur [V]
d_regime = v_regime/Vdc;           % rapport cyclique correspondant [-]

%% Moteur à l'arrêt, maintenu en équilibre contre le couple résistif (départ des essais de vitesse)
v_arret = R*i_regime;              % tension nécessaire à vitesse nulle (e = 0) [V]
d_arret = v_arret/Vdc;             % rapport cyclique correspondant [-]

%% Boucle de vitesse
I_max  = 50;                       % limite du courant demandé [A] (décision D4)
Te_max = ke*I_max;                 % couple maximal demandé par le PI de vitesse [N.m]
% Gains du PI de vitesse : réglés avec PID Tuner, boucle de courant en position idéale
% (Manual Switch sur ia* dans reglage_pi_vitesse.slx), cible ~0,1 s, Transient Behavior 0,783.
% Validés ensuite avec la boucle de courant réelle (option B1 + compensation de la f.c.é.m.).
Kp_w = 1.57; Ki_w = 0.5315;

%% Boucle de courant : gains du PI et amortissement actif
% Option A : PI seul (gains PID Tuner). Option B : PI + amortissement actif, terme -Ka*(iLb - ia).
% Passer de A à B ne change que ces valeurs ; avec Ka = 0, le schéma B redevient le schéma A.
option_courant = 'B1';   % 'A', 'B1', 'B2' ou 'B_tune'
switch option_courant
    case 'A',  Kp_i = 2.178e-6; Ki_i = 0.0871; Ka = 0;     % établissement ≈ 370 ms
    case 'B1', Kp_i = 0.26;     Ki_i = 10;     Ka = 0.30;  % ≈ 3,6 ms, dépassement ≈ 4,5 %
    case 'B2', Kp_i = 0.28;     Ki_i = 40;     Ka = 0.30;  % ≈ 13 ms, dépassement ≈ 22 %, meilleur rejet de e
    case 'B_tune', Kp_i = 0.1594; Ki_i = 5.442; Ka = 0.30; % PID Tuner (Ka = 0,30, réponse 6,6 ms, robustesse 0,729)
end

%% Matrices discrètes (régénérées si absentes ou si un pas a changé)
dossier_modele = fileparts(mfilename('fullpath'));
fichier_buck = fullfile(dossier_modele, 'BUCK.mat');
fichier_meca = fullfile(dossier_modele, 'MEC.mat');
a_generer = ~isfile(fichier_buck) || ~isfile(fichier_meca);
if ~a_generer
    b = load(fichier_buck, 'Ts_elec'); m = load(fichier_meca, 'Ts_meca');
    a_generer = ~isfield(b, 'Ts_elec') || b.Ts_elec ~= Ts_elec || ...
                ~isfield(m, 'Ts_meca') || m.Ts_meca ~= Ts_meca;
end
if a_generer
    generer_matrices(Ts_elec, Ts_meca, dossier_prof);
end
load(fichier_buck, 'Aj', 'Bj', 'Cj', 'Dj');
load(fichier_meca, 'Amd', 'Bmd');
clear b m a_generer fichier_buck fichier_meca dossier_modele
