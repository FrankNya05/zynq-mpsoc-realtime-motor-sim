
clear;
clc;
close all;

%% 1. Chargement du modèle mécanique

% Chargement des matrices discrètes et des paramètres
load('MEC_3states.mat');

%% 2. Paramètres de simulation

Duree = 30;                 % Durée de simulation (s)
t = 0:Ts:Duree;             % Vecteur temporel
N = length(t);              % Nombre d'échantillons

%% 3. Définition du courant d'induit

% Courant de test remplaçant le courant reçu du FPGA
ia = 30 * ones(1, N);

% Augmentation du courant à partir de 3 secondes
ia(t >= 3) = 40;

%% 4. Définition du couple résistif

% Couple résistif initial de 5 N.m
TL_signal = TL * ones(1, N);

% Augmentation du couple résistif à 6 secondes
TL_signal(t >= 6) = 8;

%% 5. Calcul du couple électromagnétique

% Conversion du courant électrique en couple mécanique
Te = kt * ia;

%% 6. Initialisation du modèle mécanique

% Conditions initiales physiques :
% Vitesse du rotor = 0
% Vitesse de la charge = 0
% Angle de torsion = 0
y0 = zeros(3, 1);

% Entrées au premier instant
u0 = [Te(1); TL_signal(1)];

% Calcul de l'état interne initial du modèle Tustin
% afin de respecter les conditions physiques initiales
x = Cmd \ (y0 - Dmd * u0);

% Préallocation de la mémoire pour les résultats
Y = zeros(3, N);

%% 7. Simulation du modèle mécanique discret

for k = 1:N

    % Construction du vecteur des entrées
    u = [Te(k); TL_signal(k)];

    % Calcul des sorties physiques
    Y(:, k) = Cmd * x + Dmd * u;

    % Calcul du nouvel état interne du modèle
    x_next = Amd * x + Bmd * u;

    % Mise à jour de l'état
    x = x_next;

end

%% 8. Récupération des variables physiques

wm = Y(1, :);          % Vitesse du rotor (rad/s)
wl = Y(2, :);          % Vitesse de la charge (rad/s)
thetaS = Y(3, :);      % Angle de torsion (rad)

%% 9. Calcul du couple transmis par l'arbre

T_arbre = ks * thetaS;

%% 10. Affichage des résultats

figure('Name', 'Validation du modèle mécanique', ...
       'Color', 'w');

% Courant d'induit
subplot(5, 1, 1);

plot(t, ia, 'b', 'LineWidth', 1.5);
grid on;
ylabel('Courant (A)');
title('Courant d''induit imposé');
xlim([0 Duree]);

% Couples moteur et résistif
subplot(5, 1, 2);

plot(t, Te, 'b', 'LineWidth', 1.5);
hold on;
plot(t, TL_signal, 'r', 'LineWidth', 1.5);
grid on;

ylabel('Couple (N.m)');
legend('Couple moteur', 'Couple résistif');
title('Couples appliqués au système');
xlim([0 Duree]);

% Vitesses du rotor et de la charge
subplot(5, 1, 3);

plot(t, wm, 'b', 'LineWidth', 1.5);
hold on;
plot(t, wl, 'r', 'LineWidth', 1.5);
grid on;

ylabel('Vitesse (rad/s)');
legend('Rotor', 'Charge');
title('Vitesses mécaniques');
xlim([0 Duree]);

% Angle de torsion de l'arbre
subplot(5, 1, 4);

plot(t, thetaS, 'm', 'LineWidth', 1.5);
grid on;

ylabel('Torsion (rad)');
title('Angle de torsion de l''arbre');
xlim([0 Duree]);

% Couple transmis par l'arbre
subplot(5, 1, 5);

plot(t, T_arbre, 'k', 'LineWidth', 1.5);
grid on;

ylabel('Couple (N.m)');
xlabel('Temps (s)');
title('Couple transmis par l''arbre');
xlim([0 Duree]);

sgtitle('Simulation du modèle mécanique à trois états');

%% 11. Affichage des valeurs finales

fprintf('\n--- Résultats de la simulation ---\n');

fprintf('Pas de calcul : %.2f us\n', Ts * 1e6);

fprintf('Nombre d''échantillons : %d\n', N);

fprintf('Vitesse finale du rotor : %.4f rad/s\n', ...
        wm(end));

fprintf('Vitesse finale de la charge : %.4f rad/s\n', ...
        wl(end));

fprintf('Angle de torsion final : %.4f rad\n', ...
        thetaS(end));

fprintf('Couple final transmis par l''arbre : %.4f N.m\n', ...
        T_arbre(end));

% Calcul de la vitesse théorique finale
wl_theorique = (Te(end) - TL_signal(end)) / B;

fprintf('Vitesse théorique finale : %.4f rad/s\n', ...
        wl_theorique);

%% 12. Sauvegarde des résultats

save('Resultats_test_mecanique.mat', ...
     't', 'ia', 'Te', 'TL_signal', ...
     'wm', 'wl', 'thetaS', 'T_arbre');

disp('Résultats sauvegardés avec succès.');


%% 13. Validation du régime permanent

% Calcul des valeurs théoriques à l'équilibre
wm_ref = (Te(end) - TL_signal(end)) / B;
wl_ref = wm_ref;
theta_ref = Te(end) / ks;
T_arbre_ref = Te(end);

% Valeurs finales obtenues par simulation
Y_sim = [wm(end);
         wl(end);
         thetaS(end);
         T_arbre(end)];

% Valeurs théoriques
Y_ref = [wm_ref;
         wl_ref;
         theta_ref;
         T_arbre_ref];

% Calcul des erreurs absolues
erreur_abs = abs(Y_sim - Y_ref);

% Calcul des erreurs relatives en pourcentage
erreur_pct = 100 * erreur_abs ./ abs(Y_ref);

% Création du tableau de comparaison
Grandeur = {'Vitesse rotor';
            'Vitesse charge';
            'Angle de torsion';
            'Couple arbre'};

Resultats = table(Grandeur, Y_sim, Y_ref, ...
                  erreur_abs, erreur_pct);

disp(' ');
disp('--- Validation du régime permanent ---');
disp(Resultats);

% Tolérance choisie pour notre test
Tolerance = 0.1;   % Pourcentage

if all(erreur_pct < Tolerance)

    disp('TEST REUSSI : régime permanent validé.');

else

    disp('TEST NON VALIDE : vérifier la convergence.');

end



%% 14. Validation de l'algorithme matriciel

% Reconstruction du système discret
sysdm = ss(Amd, Bmd, Cmd, Dmd, Ts);

% Construction de la matrice des entrées
U = [Te(:), TL_signal(:)];

% Calcul des conditions initiales internes
y0 = zeros(3,1);
u0 = U(1,:)';

x0 = Cmd \ (y0 - Dmd * u0);

% Simulation avec la fonction MATLAB de référence
Y_lsim = lsim(sysdm, U, t(:), x0);

% Comparaison avec notre boucle matricielle
erreur_lsim = abs(Y_lsim - Y');

% Erreur maximale pour chaque variable
erreur_max = max(erreur_lsim, [], 1);

disp(' ');
disp('--- Comparaison avec lsim ---');

fprintf('Erreur maximale rotor : %.10e rad/s\n', ...
        erreur_max(1));

fprintf('Erreur maximale charge : %.10e rad/s\n', ...
        erreur_max(2));

fprintf('Erreur maximale torsion : %.10e rad\n', ...
        erreur_max(3));

% Comparaison graphique des deux méthodes
figure('Name', 'Validation avec lsim', 'Color', 'w');

subplot(3,1,1);
plot(t, wm, 'b');
hold on;
plot(t, Y_lsim(:,1), '--r');
grid on;
ylabel('Vitesse (rad/s)');
title('Vitesse du rotor');
legend('Notre algorithme', 'lsim');

subplot(3,1,2);
plot(t, wl, 'b');
hold on;
plot(t, Y_lsim(:,2), '--r');
grid on;
ylabel('Vitesse (rad/s)');
title('Vitesse de la charge');
legend('Notre algorithme', 'lsim');

subplot(3,1,3);
plot(t, thetaS, 'b');
hold on;
plot(t, Y_lsim(:,3), '--r');
grid on;
ylabel('Torsion (rad)');
xlabel('Temps (s)');
title('Angle de torsion');
legend('Notre algorithme', 'lsim');

sgtitle('Comparaison des méthodes de simulation');
