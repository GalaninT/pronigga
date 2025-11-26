#include <iostream>
#include <string>
#include <cstring>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>

// Проверяем наличие wiringSerial.h
#ifdef __has_include
# if __has_include(<wiringSerial.h>)
#  include <wiringSerial.h>
#  define HAS_WIRINGPI 1
# else
#  define HAS_WIRINGPI 0
# endif
#else
# include <wiringSerial.h>
# define HAS_WIRINGPI 1
#endif

class RobotServer {
private:
    int server_fd, new_socket;
    struct sockaddr_in address;
    int opt = 1;
    int addrlen = sizeof(address);
    int arduino_port;
    
public:
    RobotServer(int port) {
        // Создание TCP сокета
        if ((server_fd = socket(AF_INET, SOCK_STREAM, 0)) == 0) {
            perror("socket failed");
            exit(EXIT_FAILURE);
        }
        
        // Настройка опций сокета
        if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR | SO_REUSEPORT, &opt, sizeof(opt))) {
            perror("setsockopt");
            exit(EXIT_FAILURE);
        }
        
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = INADDR_ANY;
        address.sin_port = htons(port);
        
        // Привязка сокета к порту
        if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
            perror("bind failed");
            exit(EXIT_FAILURE);
        }
        
        // Подключение к Arduino (только если wiringPi установлен)
#if HAS_WIRINGPI
        arduino_port = serialOpen("/dev/ttyACM0", 9600);
        if (arduino_port < 0) {
            std::cerr << "Unable to open serial connection to Arduino" << std::endl;
            std::cerr << "Trying alternative port /dev/ttyUSB0..." << std::endl;
            
            arduino_port = serialOpen("/dev/ttyUSB0", 9600);
            if (arduino_port < 0) {
                std::cerr << "Failed to connect to Arduino on both ports" << std::endl;
                // Не выходим - продолжаем без Arduino для тестирования
            }
        }
        
        if (arduino_port >= 0) {
            std::cout << "Connected to Arduino on port " << arduino_port << std::endl;
        }
#else
        std::cout << "wiringPi not available - running in simulation mode" << std::endl;
        arduino_port = -1;
#endif
    }
    
    void start() {
        // Прослушивание входящих подключений
        if (listen(server_fd, 3) < 0) {
            perror("listen");
            exit(EXIT_FAILURE);
        }
        
        std::cout << "Server listening on port 8080..." << std::endl;
        std::cout << "Available commands: FORWARD, BACKWARD, LEFT, RIGHT, STOP" << std::endl;
        
        while (true) {
            // Принятие входящего подключения
            if ((new_socket = accept(server_fd, (struct sockaddr *)&address, (socklen_t*)&addrlen)) < 0) {
                perror("accept");
                exit(EXIT_FAILURE);
            }
            
            handleClient(new_socket);
            close(new_socket);
        }
    }
    
private:
    void handleClient(int client_socket) {
        char buffer[1024] = {0};
        int valread;
        
        while ((valread = read(client_socket, buffer, 1024)) > 0) {
            std::string command(buffer, valread);
            // Убираем лишние символы (переносы строк и т.д.)
            command.erase(command.find_last_not_of(" \n\r\t") + 1);
            
            std::cout << "Received command: '" << command << "'" << std::endl;
            
            // Обработка команд
            processCommand(command);
            
            // Ответ клиенту
            std::string response = "Command executed: " + command + "\n";
            send(client_socket, response.c_str(), response.length(), 0);
            
            memset(buffer, 0, sizeof(buffer));
        }
    }
    
    void processCommand(const std::string& command) {
        char arduino_command = 'S'; // По умолчанию - стоп
        
        if (command == "FORWARD" || command == "F") {
            arduino_command = 'F';
            std::cout << "Moving FORWARD" << std::endl;
        }
        else if (command == "BACKWARD" || command == "B") {
            arduino_command = 'B';
            std::cout << "Moving BACKWARD" << std::endl;
        }
        else if (command == "LEFT" || command == "L") {
            arduino_command = 'L';
            std::cout << "Turning LEFT" << std::endl;
        }
        else if (command == "RIGHT" || command == "R") {
            arduino_command = 'R';
            std::cout << "Turning RIGHT" << std::endl;
        }
        else if (command == "STOP" || command == "S") {
            arduino_command = 'S';
            std::cout << "STOPPING" << std::endl;
        }
        else {
            std::cout << "Unknown command: " << command << std::endl;
            return;
        }
        
        // Отправка команды на Arduino (только если подключение установлено)
#if HAS_WIRINGPI
        if (arduino_port >= 0) {
            serialPutchar(arduino_port, arduino_command);
            std::cout << "Sent to Arduino: " << arduino_command << std::endl;
        } else {
            std::cout << "Simulation mode - Arduino not connected" << std::endl;
        }
#else
        std::cout << "Simulation mode - wiringPi not available" << std::endl;
#endif
    }
};

int main() {
    std::cout << "Starting Omega Bot Server..." << std::endl;
    
#if !HAS_WIRINGPI
    std::cout << "WARNING: wiringPi not installed. Running in simulation mode." << std::endl;
    std::cout << "To enable Arduino communication, install wiringPi:" << std::endl;
    std::cout << "sudo apt install wiringpi" << std::endl;
#endif

    RobotServer server(8080);
    server.start();
    return 0;
}
